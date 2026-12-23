find_package(GTest CONFIG REQUIRED)

include(GoogleTest)

add_executable(fish-viewer-tests
    unit/HDF5AdapterTests.cpp
    integration/HDF5FileIntegrationTests.cpp
    integration/ServerIntegrationTests.cpp
    integration/VoltageStatesIntegrationTests.cpp
)

target_include_directories(fish-viewer-tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(fish-viewer-tests
    PRIVATE
        fish-viewer-backend
        GTest::gtest
        GTest::gtest_main
)

target_compile_features(fish-viewer-tests
    PRIVATE
        cxx_std_20
)

gtest_discover_tests(
    fish-viewer-tests
    PROPERTIES
        RUN_SERIAL TRUE
)
