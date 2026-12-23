#include "fixtures/MeasurementFixture.hpp"
#include "fixtures/ServerTestFixture.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "falcon-core/physics/units/SymbolUnit.hpp"

namespace {

using fish_viewer::testing::MeasurementSpec;
using fish_viewer::testing::ServerTestFixture;
using fish_viewer::testing::writeMeasurement;

namespace units = falcon_core::physics::units;

class VoltageStatesIntegrationTests : public ServerTestFixture {};

// ============================================================
// Single voltage state
// ============================================================

TEST_F(VoltageStatesIntegrationTests, ReturnsSingleVoltageState) {
  MeasurementSpec spec;

  spec.filename = "single_voltage.hdf5";
  spec.title = "Single Voltage Measurement";

  spec.voltage_states = {{"P1", -0.125, units::SymbolUnit::Volt()}};

  writeMeasurement(database_directory_, spec);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto sessions = response.jsonBody();

  ASSERT_EQ(sessions.size(), 1);
  ASSERT_EQ(sessions[0]["files"].size(), 1);

  const auto &states = sessions[0]["files"][0]["voltage_states"];

  ASSERT_TRUE(states.is_object());
  ASSERT_TRUE(states.contains("P1"));

  EXPECT_DOUBLE_EQ(states["P1"]["voltage"].get<double>(), -0.125);

  EXPECT_EQ(states["P1"]["unit"], "V");
}

// ============================================================
// Multiple voltage states
// ============================================================

TEST_F(VoltageStatesIntegrationTests, ReturnsMultipleVoltageStates) {
  MeasurementSpec spec;

  spec.filename = "multiple_voltages.hdf5";
  spec.title = "Multiple Voltage Measurement";

  spec.voltage_states = {{"P1", -0.100, units::SymbolUnit::Volt()},
                         {"P2", -0.200, units::SymbolUnit::Volt()},
                         {"B1", 0.350, units::SymbolUnit::Volt()}};

  writeMeasurement(database_directory_, spec);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto sessions = response.jsonBody();

  ASSERT_EQ(sessions.size(), 1);
  ASSERT_EQ(sessions[0]["files"].size(), 1);

  const auto &states = sessions[0]["files"][0]["voltage_states"];

  ASSERT_EQ(states.size(), 3);

  EXPECT_DOUBLE_EQ(states["P1"]["voltage"].get<double>(), -0.100);

  EXPECT_DOUBLE_EQ(states["P2"]["voltage"].get<double>(), -0.200);

  EXPECT_DOUBLE_EQ(states["B1"]["voltage"].get<double>(), 0.350);

  EXPECT_EQ(states["P1"]["unit"], "V");
  EXPECT_EQ(states["P2"]["unit"], "V");
  EXPECT_EQ(states["B1"]["unit"], "V");
}

// ============================================================
// Different units
// ============================================================

TEST_F(VoltageStatesIntegrationTests, PreservesVoltageUnits) {
  MeasurementSpec spec;

  spec.filename = "mixed_units.hdf5";

  spec.voltage_states = {{"P1", -0.125, units::SymbolUnit::Volt()},
                         {"P2", -125.0, units::SymbolUnit::MilliVolt()}};

  writeMeasurement(database_directory_, spec);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto states = response.jsonBody()[0]["files"][0]["voltage_states"];

  ASSERT_EQ(states.size(), 2);

  EXPECT_DOUBLE_EQ(states["P1"]["voltage"].get<double>(), -0.125);

  EXPECT_EQ(states["P1"]["unit"], "V");

  EXPECT_DOUBLE_EQ(states["P2"]["voltage"].get<double>(), -125.0);

  EXPECT_EQ(states["P2"]["unit"], "mV");
}

// ============================================================
// Empty voltage states
// ============================================================

TEST_F(VoltageStatesIntegrationTests, EmptyVoltageStatesReturnsEmptyObject) {
  MeasurementSpec spec;

  spec.filename = "no_voltages.hdf5";

  writeMeasurement(database_directory_, spec);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto states = response.jsonBody()[0]["files"][0]["voltage_states"];

  ASSERT_TRUE(states.is_object());

  EXPECT_TRUE(states.empty());
}

// ============================================================
// Voltage states survive HDF5 round trip
// ============================================================

TEST_F(VoltageStatesIntegrationTests, VoltageStatesSurviveHDF5RoundTrip) {
  MeasurementSpec spec;

  spec.filename = "voltage_roundtrip.hdf5";

  spec.voltage_states = {{"P1", -0.125, units::SymbolUnit::Volt()},
                         {"P2", 0.250, units::SymbolUnit::Volt()}};

  const auto path = writeMeasurement(database_directory_, spec);

  // Read the HDF5 file through Falcon directly.
  const auto loaded =
      falcon_core::communications::HDF5Data::from_file(path.string());

  ASSERT_NE(loaded, nullptr);

  const auto metadata = loaded->metadata();

  ASSERT_NE(metadata, nullptr);

  ASSERT_TRUE(metadata->contains("device_voltage_states"));

  const std::string serialized = metadata->at("device_voltage_states");

  const auto restored = falcon_core::generic::Song::from_json_string<
      falcon_core::communications::voltage_states::DeviceVoltageStates>(
      serialized);

  ASSERT_NE(restored, nullptr);

  const auto restored_states = restored->states();

  ASSERT_NE(restored_states, nullptr);
  ASSERT_EQ(restored_states->size(), 2);

  EXPECT_EQ(restored_states->at(0)->connection()->name(), "P1");

  EXPECT_DOUBLE_EQ(restored_states->at(0)->voltage(), -0.125);

  EXPECT_EQ(restored_states->at(1)->connection()->name(), "P2");

  EXPECT_DOUBLE_EQ(restored_states->at(1)->voltage(), 0.250);

  // Now verify the same values through Crow.
  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto states = response.jsonBody()[0]["files"][0]["voltage_states"];

  ASSERT_EQ(states.size(), 2);

  EXPECT_DOUBLE_EQ(states["P1"]["voltage"].get<double>(), -0.125);

  EXPECT_DOUBLE_EQ(states["P2"]["voltage"].get<double>(), 0.250);
}

// ============================================================
// Voltage states remain associated with the correct file
// ============================================================

TEST_F(VoltageStatesIntegrationTests,
       VoltageStatesRemainAssociatedWithCorrectMeasurement) {
  MeasurementSpec first;

  first.filename = "first.hdf5";
  first.title = "First";
  first.timestamp = 100;

  first.voltage_states = {{"P1", -0.100, units::SymbolUnit::Volt()}};

  MeasurementSpec second;

  second.filename = "second.hdf5";
  second.title = "Second";
  second.timestamp = 200;

  second.voltage_states = {{"P1", -0.500, units::SymbolUnit::Volt()}};

  writeMeasurement(database_directory_, first);
  writeMeasurement(database_directory_, second);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto files = response.jsonBody()[0]["files"];

  ASSERT_EQ(files.size(), 2);

  // Newest measurement first.
  EXPECT_EQ(files[0]["measurement_title"], "Second");
  EXPECT_EQ(files[1]["measurement_title"], "First");

  EXPECT_DOUBLE_EQ(files[0]["voltage_states"]["P1"]["voltage"].get<double>(),
                   -0.500);

  EXPECT_DOUBLE_EQ(files[1]["voltage_states"]["P1"]["voltage"].get<double>(),
                   -0.100);
}

} // namespace
