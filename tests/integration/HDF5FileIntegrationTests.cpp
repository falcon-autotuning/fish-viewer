#include "fixtures/HDF5TestFixture.hpp"

#include <gtest/gtest.h>

#include <fstream>
#include <stdexcept>

#include "fish_viewer/HDF5Adapter.hpp"

namespace {

using fish_viewer::HDF5Adapter;
using fish_viewer::testing::HDF5TestFixture;

class HDF5FileIntegrationTests : public HDF5TestFixture {};

TEST_F(HDF5FileIntegrationTests, RejectsNonexistentFile) {
  const auto path = filePath("missing.hdf5");

  ASSERT_FALSE(std::filesystem::exists(path));

  EXPECT_THROW(HDF5Adapter::fromFile(path), std::runtime_error);
}

TEST_F(HDF5FileIntegrationTests, RejectsDirectoryInsteadOfFile) {
  EXPECT_THROW(HDF5Adapter::fromFile(temporary_directory_), std::runtime_error);
}

TEST_F(HDF5FileIntegrationTests, RejectsInvalidHDF5Contents) {
  const auto path = filePath("invalid.hdf5");

  {
    std::ofstream output(path);
    output << "This is not an HDF5 file";
  }

  ASSERT_TRUE(std::filesystem::exists(path));

  EXPECT_ANY_THROW(HDF5Adapter::fromFile(path));
}

} // namespace
