cmake_minimum_required(VERSION 3.20)
project(fish-viewer VERSION 1.0.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(BUILD_TESTS "Build tests" ON)
option(USE_CCACHE "Enable compiler cache" ON)
option(ENABLE_PCH "Enable precompiled headers" ON)

option(
    FISH_VIEWER_BUILD_ADAPTER
    "Build the HDF5 adapter"
    OFF
)

option(
    FISH_VIEWER_BUILD_SERVER
    "Build the HTTP server"
    OFF
)

if(FISH_VIEWER_BUILD_SERVER AND NOT FISH_VIEWER_BUILD_ADAPTER)
  message(FATAL_ERROR
        "Fish Viewer server requires the HDF5 adapter"
    )
endif()

if(WIN32)
  add_compile_definitions(NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()

if(USE_CCACHE)
  find_program(SCCACHE_PROGRAM sccache)

  if(SCCACHE_PROGRAM)
    set(CMAKE_CXX_COMPILER_LAUNCHER ${SCCACHE_PROGRAM})
  else()
    find_program(CCACHE_PROGRAM ccache)

    if(CCACHE_PROGRAM)
      set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
    endif()
  endif()
endif()

# ============================================================
# Dependencies
# ============================================================

if(FISH_VIEWER_BUILD_ADAPTER)
  find_package(nlohmann_json CONFIG REQUIRED)
  find_package(falcon-core CONFIG REQUIRED)
  find_package(HDF5 CONFIG REQUIRED COMPONENTS C CXX)
endif()

if(FISH_VIEWER_BUILD_SERVER)
  find_package(Crow CONFIG REQUIRED)
endif()

# ============================================================
# HDF5 adapter
# ============================================================

if(FISH_VIEWER_BUILD_ADAPTER)

  add_library(fish-viewer-adapter STATIC
        src/HDF5Adapter.cpp
    )

  add_library(
        falcon::fish-viewer-adapter
        ALIAS fish-viewer-adapter
    )

  set_target_properties(fish-viewer-adapter PROPERTIES
        EXPORT_NAME fish-viewer-adapter
        VERSION ${PROJECT_VERSION}
    )

  target_include_directories(fish-viewer-adapter
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )

  target_link_libraries(fish-viewer-adapter
        PUBLIC
            nlohmann_json::nlohmann_json
            falcon-core::falcon-core
    )

  if(MSVC)
    target_compile_options(
            fish-viewer-adapter PRIVATE /W4
        )
  else()
    target_compile_options(
            fish-viewer-adapter PRIVATE
            -Wall -Wextra -Wpedantic
        )
  endif()

  if(ENABLE_PCH)
    target_precompile_headers(fish-viewer-adapter
            PRIVATE
                <string>
                <vector>
                <memory>
                <optional>
        )
  endif()

endif()

# ============================================================
# HTTP backend
# ============================================================

if(FISH_VIEWER_BUILD_SERVER)

  add_library(fish-viewer-backend STATIC
        src/Server.cpp
    )

  add_library(
        falcon::fish-viewer-backend
        ALIAS fish-viewer-backend
    )

  set_target_properties(fish-viewer-backend PROPERTIES
        EXPORT_NAME fish-viewer-backend
        VERSION ${PROJECT_VERSION}
    )

  target_include_directories(fish-viewer-backend
        PUBLIC
            $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )

  target_link_libraries(fish-viewer-backend
        PUBLIC
            fish-viewer-adapter
            Crow::Crow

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
    )

  if(MSVC)
    target_compile_options(
            fish-viewer-backend PRIVATE /W4
        )
  else()
    target_compile_options(
            fish-viewer-backend PRIVATE
            -Wall -Wextra -Wpedantic
        )
  endif()

  if(ENABLE_PCH)
    target_precompile_headers(fish-viewer-backend
            PRIVATE
                <string>
                <vector>
                <memory>
                <variant>
                <optional>
                <map>
        )
  endif()

endif()

# ============================================================
# Tests
# ============================================================

if(BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

# ============================================================
# Installation
# ============================================================

set(FISH_VIEWER_INSTALL_TARGETS)

if(FISH_VIEWER_BUILD_ADAPTER)
  list(APPEND FISH_VIEWER_INSTALL_TARGETS
        fish-viewer-adapter
    )
endif()

if(FISH_VIEWER_BUILD_SERVER)
  list(APPEND FISH_VIEWER_INSTALL_TARGETS
        fish-viewer-backend
        fish-backend
    )
endif()

install(
    TARGETS ${FISH_VIEWER_INSTALL_TARGETS}
    EXPORT fish-backend-targets

    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}

    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

if(FISH_VIEWER_BUILD_ADAPTER)
  install(
        FILES
            include/fish_viewer/HDF5Adapter.hpp
        DESTINATION
            ${CMAKE_INSTALL_INCLUDEDIR}/fish_viewer
    )
endif()

if(FISH_VIEWER_BUILD_SERVER)
  install(
        FILES
            include/fish_viewer/Server.hpp
        DESTINATION
            ${CMAKE_INSTALL_INCLUDEDIR}/fish_viewer
    )
endif()

# ============================================================
# CMake package
# ============================================================

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/fish-backend-config-version.cmake"

    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

configure_package_config_file(
    cmake/fish-backend-config.cmake.in

    "${CMAKE_CURRENT_BINARY_DIR}/fish-backend-config.cmake"

    INSTALL_DESTINATION
        ${CMAKE_INSTALL_DATADIR}/fish-backend
)

install(
    EXPORT fish-backend-targets

    FILE fish-backend-targets.cmake
    NAMESPACE falcon::

    DESTINATION
        ${CMAKE_INSTALL_DATADIR}/fish-backend
)

install(
    FILES
        "${CMAKE_CURRENT_BINARY_DIR}/fish-backend-config.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/fish-backend-config-version.cmake"

    DESTINATION
        ${CMAKE_INSTALL_DATADIR}/fish-backend
)
