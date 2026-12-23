#pragma once

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <random>
#include <string>

namespace fish_viewer::testing {

namespace fs = std::filesystem;

class HDF5TestFixture : public ::testing::Test {
protected:
  fs::path temporary_directory_;

  void SetUp() override {
    const auto timestamp =
        std::chrono::steady_clock::now().time_since_epoch().count();

    const auto random_value = std::random_device{}();

    temporary_directory_ = fs::temp_directory_path() /
                           ("fish-viewer-test-" + std::to_string(timestamp) +
                            "-" + std::to_string(random_value));

    fs::create_directories(temporary_directory_);
  }

  void TearDown() override {
    std::error_code ec;

    fs::remove_all(temporary_directory_, ec);
  }

  fs::path filePath(const std::string &filename) const {
    return temporary_directory_ / filename;
  }
};

} // namespace fish_viewer::testing
