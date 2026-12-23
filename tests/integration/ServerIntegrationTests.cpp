#include "fixtures/MeasurementFixture.hpp"
#include "fixtures/ServerTestFixture.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

namespace {
using fish_viewer::testing::json;
using fish_viewer::testing::MeasurementSpec;
using fish_viewer::testing::ServerTestFixture;
using fish_viewer::testing::writeMeasurement;

class ServerIntegrationTests : public ServerTestFixture {};

// ============================================================
// Health endpoint
// ============================================================

TEST_F(ServerIntegrationTests, HealthEndpointReturnsOK) {
  const auto response = get("/api/health");

  ASSERT_EQ(response.status, 200);

  const auto body = response.jsonBody();

  EXPECT_EQ(body.at("status"), "ok");
  EXPECT_EQ(body.at("service"), "fish-viewer");
}

// ============================================================
// Database directory configuration
// ============================================================

TEST_F(ServerIntegrationTests, FilesWithoutDatabaseReturnsError) {
  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 400);

  const auto body = response.jsonBody();

  EXPECT_EQ(body.at("error"), "Database directory not set");
}

TEST_F(ServerIntegrationTests, SetDatabaseDirectoryAcceptsValidPath) {
  const auto response = setDatabaseDirectory(database_directory_);

  ASSERT_EQ(response.status, 200);

  const auto body = response.jsonBody();

  EXPECT_TRUE(body.contains("message"));

  EXPECT_NE(
      body.at("message").get<std::string>().find(database_directory_.string()),
      std::string::npos);
}

TEST_F(ServerIntegrationTests, SetDatabaseDirectoryRejectsMissingPath) {
  const auto missing = temporary_directory_ / "does-not-exist";

  ASSERT_FALSE(std::filesystem::exists(missing));

  const auto response = setDatabaseDirectory(missing);

  EXPECT_EQ(response.status, 400);
  EXPECT_TRUE(response.jsonBody().contains("error"));
}

TEST_F(ServerIntegrationTests, SetDatabaseDirectoryRejectsFilePath) {
  const auto file = createTextFile("ordinary.txt", "test");

  const auto response = setDatabaseDirectory(file);

  EXPECT_EQ(response.status, 400);
  EXPECT_TRUE(response.jsonBody().contains("error"));
}

TEST_F(ServerIntegrationTests, SetDatabaseDirectoryRejectsEmptyString) {
  const auto response =
      post("/api/set_database_directory", {{"database_directory", ""}});

  EXPECT_EQ(response.status, 400);
}

TEST_F(ServerIntegrationTests, SetDatabaseDirectoryRejectsWrongType) {
  const auto response =
      post("/api/set_database_directory", {{"database_directory", 123}});

  EXPECT_EQ(response.status, 400);
}

TEST_F(ServerIntegrationTests, SetDatabaseDirectoryRejectsMissingField) {
  const auto response = post("/api/set_database_directory", json::object());

  EXPECT_EQ(response.status, 400);
}

// ============================================================
// File listing
// ============================================================

TEST_F(ServerIntegrationTests, EmptyDatabaseReturnsEmptyArray) {
  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto body = response.jsonBody();

  ASSERT_TRUE(body.is_array());

  EXPECT_TRUE(body.empty());
}

TEST_F(ServerIntegrationTests, IgnoresNonHDF5Files) {
  createTextFile("notes.txt", "This is not an HDF5 measurement");

  createTextFile("nested/config.json", R"({"name":"test"})");

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto body = response.jsonBody();

  ASSERT_TRUE(body.is_array());

  EXPECT_TRUE(body.empty());
}

TEST_F(ServerIntegrationTests, InvalidHDF5FileDoesNotCrashServer) {
  createTextFile("invalid.hdf5", "not an HDF5 file");

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto body = response.jsonBody();

  ASSERT_TRUE(body.is_array());

  EXPECT_TRUE(body.empty());

  // Server should remain responsive after deserialization
  // fails for an individual file.
  EXPECT_EQ(get("/api/health").status, 200);
}

// ============================================================
// Data endpoint
// ============================================================

TEST_F(ServerIntegrationTests, DataWithoutDatabaseReturnsError) {
  const auto response = get("/api/data/example.hdf5");

  EXPECT_EQ(response.status, 400);

  EXPECT_EQ(response.jsonBody().at("error"), "Database directory not set");
}

TEST_F(ServerIntegrationTests, MissingDataFileReturns404) {
  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/data/missing.hdf5");

  EXPECT_EQ(response.status, 404);
}

TEST_F(ServerIntegrationTests, UnsupportedFileTypeReturns400) {
  createTextFile("notes.txt", "not an HDF5 file");

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/data/notes.txt");

  EXPECT_EQ(response.status, 400);
}

TEST_F(ServerIntegrationTests, RejectsPathTraversal) {
  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/data/../outside.hdf5");

  EXPECT_EQ(response.status, 403);
}

TEST_F(ServerIntegrationTests, RejectsNestedPathTraversal) {
  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/data/subdir/../../outside.hdf5");

  EXPECT_EQ(response.status, 403);
}

// ============================================================
// Directory switching
// ============================================================

TEST_F(ServerIntegrationTests, SwitchingDatabaseDirectoriesSucceeds) {
  const auto first = database_directory_;

  const auto second = temporary_directory_ / "second-database";

  std::filesystem::create_directories(second);

  ASSERT_EQ(setDatabaseDirectory(first).status, 200);

  ASSERT_EQ(setDatabaseDirectory(second).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  EXPECT_TRUE(response.jsonBody().empty());
}

// ============================================================
// JSON response contract
// ============================================================

TEST_F(ServerIntegrationTests, HealthResponseUsesJSONContentType) {
  const auto response = get("/api/health");

  EXPECT_EQ(response.status, 200);

  EXPECT_NE(response.content_type.find("application/json"), std::string::npos);
}

TEST_F(ServerIntegrationTests, ErrorResponseUsesJSONContentType) {
  const auto response = get("/api/files");

  EXPECT_EQ(response.status, 400);

  EXPECT_NE(response.content_type.find("application/json"), std::string::npos);
}

TEST_F(ServerIntegrationTests, FindsFilesRecursively) {
  MeasurementSpec first;
  first.filename = "first.hdf5";
  first.title = "First Measurement";
  first.timestamp = 100;

  MeasurementSpec second;
  second.filename = "nested/deep/second.hdf5";
  second.title = "Second Measurement";
  second.timestamp = 200;

  writeMeasurement(database_directory_, first);
  writeMeasurement(database_directory_, second);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto sessions = response.jsonBody();

  ASSERT_TRUE(sessions.is_array());
  ASSERT_EQ(sessions.size(), 1);

  const auto &files = sessions[0]["files"];

  ASSERT_EQ(files.size(), 2);

  EXPECT_EQ(files[0]["measurement_title"], "Second Measurement");

  EXPECT_EQ(files[1]["measurement_title"], "First Measurement");
}

TEST_F(ServerIntegrationTests, GroupsFilesBySession) {
  MeasurementSpec first;
  first.filename = "session_a/first.hdf5";
  first.session_id = "session-a";
  first.timestamp = 100;

  MeasurementSpec second;
  second.filename = "session_a/second.hdf5";
  second.session_id = "session-a";
  second.timestamp = 200;

  MeasurementSpec third;
  third.filename = "session_b/third.hdf5";
  third.session_id = "session-b";
  third.timestamp = 300;

  writeMeasurement(database_directory_, first);
  writeMeasurement(database_directory_, second);
  writeMeasurement(database_directory_, third);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto sessions = response.jsonBody();

  ASSERT_EQ(sessions.size(), 2);

  EXPECT_EQ(sessions[0]["session_id"], "session-b");
  EXPECT_EQ(sessions[0]["files"].size(), 1);

  EXPECT_EQ(sessions[1]["session_id"], "session-a");
  EXPECT_EQ(sessions[1]["files"].size(), 2);
}

TEST_F(ServerIntegrationTests, SortsFilesNewestFirst) {
  const std::vector<std::pair<int, std::string>> measurements = {
      {100, "Oldest"}, {300, "Newest"}, {200, "Middle"}};

  int id = 0;

  for (const auto &[timestamp, title] : measurements) {
    MeasurementSpec spec;

    spec.filename = "measurement_" + std::to_string(id) + ".hdf5";

    spec.title = title;
    spec.timestamp = timestamp;
    spec.unique_id = ++id;

    writeMeasurement(database_directory_, spec);
  }

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto sessions = response.jsonBody();

  ASSERT_EQ(sessions.size(), 1);

  const auto &files = sessions[0]["files"];

  ASSERT_EQ(files.size(), 3);

  EXPECT_EQ(files[0]["measurement_title"], "Newest");
  EXPECT_EQ(files[1]["measurement_title"], "Middle");
  EXPECT_EQ(files[2]["measurement_title"], "Oldest");
}

TEST_F(ServerIntegrationTests, RemovesDeletedFilesFromCache) {
  MeasurementSpec first;
  first.filename = "first.hdf5";
  first.title = "First";

  MeasurementSpec second;
  second.filename = "second.hdf5";
  second.title = "Second";

  const auto first_path = writeMeasurement(database_directory_, first);

  writeMeasurement(database_directory_, second);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);
  ASSERT_EQ(response.jsonBody()[0]["files"].size(), 2);

  ASSERT_TRUE(std::filesystem::remove(first_path));

  response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto files = response.jsonBody()[0]["files"];

  ASSERT_EQ(files.size(), 1);

  EXPECT_EQ(files[0]["measurement_title"], "Second");
}

TEST_F(ServerIntegrationTests, ReloadsModifiedFiles) {
  MeasurementSpec original;
  original.filename = "changing.hdf5";
  original.title = "Original";
  original.timestamp = 100;

  const auto path = writeMeasurement(database_directory_, original);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  EXPECT_EQ(response.jsonBody()[0]["files"][0]["measurement_title"],
            "Original");

  MeasurementSpec updated = original;
  updated.title = "Updated";
  updated.timestamp = 200;
  updated.values = {100.0, 200.0, 300.0};

  writeMeasurement(database_directory_, updated);

  // Ensure the filesystem timestamp differs even on
  // filesystems with coarse timestamp resolution.
  const auto previous_time = std::filesystem::last_write_time(path);

  std::filesystem::last_write_time(path,
                                   previous_time + std::chrono::seconds(2));

  response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto files = response.jsonBody()[0]["files"];

  ASSERT_EQ(files.size(), 1);

  EXPECT_EQ(files[0]["measurement_title"], "Updated");

  EXPECT_EQ(files[0]["timestamp"], 200);
}

TEST_F(ServerIntegrationTests, ReturnsValidMeasurementData) {
  MeasurementSpec spec;
  spec.filename = "measurement.hdf5";
  spec.title = "Charge Scan";
  spec.timestamp = 123456;
  spec.unique_id = 42;
  spec.dimensions = {3};
  spec.values = {10.0, 20.0, 30.0};

  writeMeasurement(database_directory_, spec);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto sessions = response.jsonBody();

  ASSERT_EQ(sessions.size(), 1);
  ASSERT_EQ(sessions[0]["files"].size(), 1);

  const auto &file = sessions[0]["files"][0];

  EXPECT_EQ(file["measurement_title"], "Charge Scan");
  EXPECT_EQ(file["timestamp"], 123456);

  const auto &data = file["data"];

  EXPECT_EQ(data["measurement_title"], "Charge Scan");

  EXPECT_EQ(data["unique_id"], 42);

  ASSERT_TRUE(data.contains("dimensions"));
  ASSERT_TRUE(data.contains("domains"));
  ASSERT_TRUE(data.contains("ranges"));
  ASSERT_TRUE(data.contains("metadata"));

  EXPECT_EQ(data["dimensions"]["dim0"]["int"], 3);

  ASSERT_TRUE(data["domains"].contains("dim0"));

  EXPECT_EQ(data["domains"]["dim0"]["labels"]["Vg1"]["start"], 0.0);

  EXPECT_EQ(data["domains"]["dim0"]["labels"]["Vg1"]["stop"], 2.0);

  ASSERT_TRUE(data["ranges"].contains("Sensor1"));

  const auto &range = data["ranges"]["Sensor1"];

  EXPECT_EQ(range["data"], "10,20,30");

  EXPECT_EQ(range["unit"], "nA");
}

TEST_F(ServerIntegrationTests, ReturnsTwoDimensionalMeasurement) {
  MeasurementSpec spec;

  spec.filename = "charge_stability.hdf5";
  spec.title = "2D Charge Stability";
  spec.dimensions = {2, 3};

  spec.values = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};

  writeMeasurement(database_directory_, spec);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto data = response.jsonBody()[0]["files"][0]["data"];

  EXPECT_EQ(data["dimensions"]["dim0"]["int"], 2);
  EXPECT_EQ(data["dimensions"]["dim1"]["int"], 3);

  ASSERT_TRUE(data["domains"].contains("dim0"));
  ASSERT_TRUE(data["domains"].contains("dim1"));

  ASSERT_TRUE(data["ranges"].contains("Sensor1"));

  EXPECT_EQ(data["ranges"]["Sensor1"]["data"], "1,2,3,4,5,6");
}

TEST_F(ServerIntegrationTests, InvalidHDF5FileDoesNotHideValidMeasurements) {
  MeasurementSpec valid;

  valid.filename = "valid.hdf5";
  valid.title = "Valid Measurement";
  valid.timestamp = 100;

  writeMeasurement(database_directory_, valid);

  createTextFile("invalid.hdf5", "not an HDF5 file");

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto sessions = response.jsonBody();

  ASSERT_EQ(sessions.size(), 1);
  ASSERT_EQ(sessions[0]["files"].size(), 1);

  EXPECT_EQ(sessions[0]["files"][0]["measurement_title"], "Valid Measurement");
}

TEST_F(ServerIntegrationTests, FindsH5FilesRecursively) {
  MeasurementSpec spec;

  spec.filename = "2026/12/22/measurement.h5";

  spec.title = "H5 Measurement";
  spec.timestamp = 123456;

  writeMeasurement(database_directory_, spec);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto sessions = response.jsonBody();

  ASSERT_EQ(sessions.size(), 1);
  ASSERT_EQ(sessions[0]["files"].size(), 1);

  EXPECT_EQ(sessions[0]["files"][0]["measurement_title"], "H5 Measurement");
}

TEST_F(ServerIntegrationTests, PreservesMultipleCoupledSweepParameters) {
  MeasurementSpec spec;

  spec.filename = "coupled_sweep.hdf5";
  spec.title = "Coupled Sweep";
  spec.timestamp = 1000;
  spec.unique_id = 101;

  spec.dimensions = {3};
  spec.values = {10.0, 20.0, 30.0};

  spec.sweep_parameters = {
      {{"Vg1", "P1", 0.0, 1.0,
        falcon_core::physics::units::SymbolUnit::MilliVolt()},
       {"Vg2", "P2", -2.0, 2.0,
        falcon_core::physics::units::SymbolUnit::MilliVolt()},
       {"Vg3", "B1", 0.5, 1.5,
        falcon_core::physics::units::SymbolUnit::Volt()}}};

  writeMeasurement(database_directory_, spec);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto sessions = response.jsonBody();

  ASSERT_EQ(sessions.size(), 1);
  ASSERT_EQ(sessions[0]["files"].size(), 1);

  const auto &data = sessions[0]["files"][0]["data"];

  ASSERT_EQ(data["dimensions"]["dim0"]["int"], 3);

  const auto &labels = data["domains"]["dim0"]["labels"];

  ASSERT_TRUE(labels.is_object());

  ASSERT_EQ(labels.size(), 3);

  ASSERT_TRUE(labels.contains("Vg1"));
  ASSERT_TRUE(labels.contains("Vg2"));
  ASSERT_TRUE(labels.contains("Vg3"));

  EXPECT_DOUBLE_EQ(labels["Vg1"]["start"].get<double>(), 0.0);

  EXPECT_DOUBLE_EQ(labels["Vg1"]["stop"].get<double>(), 1.0);

  EXPECT_EQ(labels["Vg1"]["unit"], "mV");

  EXPECT_DOUBLE_EQ(labels["Vg2"]["start"].get<double>(), -2.0);

  EXPECT_DOUBLE_EQ(labels["Vg2"]["stop"].get<double>(), 2.0);

  EXPECT_EQ(labels["Vg2"]["unit"], "mV");

  EXPECT_DOUBLE_EQ(labels["Vg3"]["start"].get<double>(), 0.5);

  EXPECT_DOUBLE_EQ(labels["Vg3"]["stop"].get<double>(), 1.5);

  EXPECT_EQ(labels["Vg3"]["unit"], "V");
}

TEST_F(ServerIntegrationTests, PreservesMultipleMeasuredRanges) {
  MeasurementSpec spec;

  spec.filename = "multiple_ranges.hdf5";
  spec.title = "Multiple Measured Ranges";
  spec.timestamp = 2000;
  spec.unique_id = 102;

  spec.dimensions = {3};

  spec.measured_ranges = {
      {"sensor_1",
       "O1",
       {1.0, 2.0, 3.0},
       falcon_core::physics::units::SymbolUnit::NanoAmpere()},
      {"sensor_2",
       "O2",
       {4.0, 5.0, 6.0},
       falcon_core::physics::units::SymbolUnit::MicroAmpere()},
      {"sensor_3",
       "S1",
       {7.0, 8.0, 9.0},
       falcon_core::physics::units::SymbolUnit::Volt()}};

  writeMeasurement(database_directory_, spec);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto sessions = response.jsonBody();

  ASSERT_EQ(sessions.size(), 1);
  ASSERT_EQ(sessions[0]["files"].size(), 1);

  const auto &data = sessions[0]["files"][0]["data"];

  const auto &ranges = data["ranges"];

  ASSERT_TRUE(ranges.is_object());

  ASSERT_EQ(ranges.size(), 3);

  ASSERT_TRUE(ranges.contains("O1"));
  ASSERT_TRUE(ranges.contains("O2"));
  ASSERT_TRUE(ranges.contains("S1"));

  EXPECT_EQ(ranges["O1"]["data"], "1,2,3");

  EXPECT_EQ(ranges["O1"]["unit"], "nA");

  EXPECT_EQ(ranges["O2"]["data"], "4,5,6");

  EXPECT_EQ(ranges["O2"]["unit"], "μA");

  EXPECT_EQ(ranges["S1"]["data"], "7,8,9");

  EXPECT_EQ(ranges["S1"]["unit"], "V");
}

TEST_F(ServerIntegrationTests, PreservesInstrumentPortConnectionMapping) {
  MeasurementSpec spec;

  spec.filename = "connection_mapping.hdf5";
  spec.title = "Connection Mapping";
  spec.timestamp = 3000;
  spec.unique_id = 103;

  spec.dimensions = {3};
  spec.values = {10.0, 20.0, 30.0};

  spec.sweep_parameters = {{{"QARRAY.source.1.voltage", "P1", 0.0, 1.0,
                             falcon_core::physics::units::SymbolUnit::Volt()},
                            {"QARRAY.source.2.voltage", "P2", -1.0, 1.0,
                             falcon_core::physics::units::SymbolUnit::Volt()},
                            {"QARRAY.source.3.voltage", "B1", 0.5, 1.5,
                             falcon_core::physics::units::SymbolUnit::Volt()}}};

  writeMeasurement(database_directory_, spec);

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto sessions = response.jsonBody();

  ASSERT_EQ(sessions.size(), 1);
  ASSERT_EQ(sessions[0]["files"].size(), 1);

  const auto &labels =
      sessions[0]["files"][0]["data"]["domains"]["dim0"]["labels"];

  ASSERT_EQ(labels.size(), 3);

  EXPECT_EQ(labels["QARRAY.source.1.voltage"]["connection"], "P1");

  EXPECT_EQ(labels["QARRAY.source.2.voltage"]["connection"], "P2");

  EXPECT_EQ(labels["QARRAY.source.3.voltage"]["connection"], "B1");

  EXPECT_EQ(labels["QARRAY.source.1.voltage"]["instrument_port"],
            "QARRAY.source.1.voltage");

  EXPECT_EQ(labels["QARRAY.source.1.voltage"]["instrument"], "test-instrument");
}

TEST_F(ServerIntegrationTests, PreservesUnmappedInstrumentPort) {
  MeasurementSpec spec;

  spec.filename = "unmapped_instrument_port.hdf5";
  spec.title = "Unmapped Instrument Port";
  spec.timestamp = 4000;
  spec.unique_id = 104;

  spec.dimensions = {3};
  spec.values = {10.0, 20.0, 30.0};

  // An empty connection name means the InstrumentPort
  // has no pseudo_name.
  spec.sweep_parameters = {{{"QARRAY.source.1.voltage", "", 0.0, 1.0,
                             falcon_core::physics::units::SymbolUnit::Volt()}}};

  const auto path = writeMeasurement(database_directory_, spec);

  ASSERT_TRUE(std::filesystem::exists(path));

  ASSERT_EQ(setDatabaseDirectory(database_directory_).status, 200);

  const auto response = get("/api/files");

  ASSERT_EQ(response.status, 200);

  const auto sessions = response.jsonBody();

  ASSERT_TRUE(sessions.is_array());
  ASSERT_EQ(sessions.size(), 1);
  ASSERT_EQ(sessions[0]["files"].size(), 1);

  const auto &file = sessions[0]["files"][0];

  EXPECT_EQ(file["measurement_title"], "Unmapped Instrument Port");

  const auto &labels = file["data"]["domains"]["dim0"]["labels"];

  ASSERT_TRUE(labels.is_object());
  ASSERT_EQ(labels.size(), 1);

  const std::string instrument_port = "QARRAY.source.1.voltage";

  ASSERT_TRUE(labels.contains(instrument_port));

  const auto &domain = labels[instrument_port];

  // The original instrument identifier must survive.
  ASSERT_TRUE(domain.contains("instrument_port"));

  EXPECT_EQ(domain["instrument_port"], instrument_port);

  // No physical device connection was configured.
  ASSERT_TRUE(domain.contains("connection"));

  EXPECT_TRUE(domain["connection"].is_null());

  // Other domain information must remain intact.
  EXPECT_DOUBLE_EQ(domain["start"].get<double>(), 0.0);

  EXPECT_DOUBLE_EQ(domain["stop"].get<double>(), 1.0);

  EXPECT_EQ(domain["unit"], "V");

  EXPECT_EQ(domain["instrument"], "test-instrument");
}

} // namespace
