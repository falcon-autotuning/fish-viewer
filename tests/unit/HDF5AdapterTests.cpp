#include "falcon-core/generic/Map.hpp"
#include "falcon-core/math/Axes.hpp"
#include <gtest/gtest.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace {

namespace fc = falcon_core;
using json = nlohmann::json;

class HDF5AdapterTests : public ::testing::Test {
protected:
  using Metadata = fc::generic::Map<std::string, std::string>;

  std::shared_ptr<Metadata> metadata_;

  void SetUp() override { metadata_ = Metadata::create_empty(); }
};

TEST_F(HDF5AdapterTests, PreservesMeasurementMetadata) {
  metadata_->insert_or_assign("session_id", "test-session-123");

  metadata_->insert_or_assign("experiment", "charge-stability");

  ASSERT_TRUE(metadata_->contains("session_id"));

  EXPECT_EQ(metadata_->at("session_id"), "test-session-123");

  EXPECT_EQ(metadata_->at("experiment"), "charge-stability");
}

TEST_F(HDF5AdapterTests, MetadataOverwriteUsesLatestValue) {
  metadata_->insert_or_assign("session_id", "original");

  metadata_->insert_or_assign("session_id", "updated");

  EXPECT_EQ(metadata_->size(), 1);
  EXPECT_EQ(metadata_->at("session_id"), "updated");
}

TEST_F(HDF5AdapterTests, ShapeContainerPreservesAxisOrder) {
  auto shape = std::make_shared<fc::math::Axes<int>>(std::vector<int>{64, 128});

  ASSERT_EQ(shape->size(), 2);

  EXPECT_EQ(shape->at(0), 64);
  EXPECT_EQ(shape->at(1), 128);
}

} // namespace
