#pragma once

#include <crow.h>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace fish_viewer {

namespace fs = std::filesystem;
using json = nlohmann::json;

struct CachedFile {
  fs::path path;
  fs::file_time_type last_modified;
  std::uintmax_t file_size = 0;

  json data;
  std::string measurement_title = "Untitled";
  double timestamp = 0.0;

  json voltage_states = json::object();

  std::string session_id = "uncategorized";
};

class Server {
public:
  explicit Server(std::string host = "127.0.0.1", std::uint16_t port = 5002);

  void run();
  void stop();

private:
  void registerRoutes();

  crow::response handleSetDatabaseDirectory(const crow::request &request);

  crow::response handleListFiles();

  crow::response handleGetFileData(const std::string &filename);

  crow::response handleIndex();

  crow::response handleHealth();

  std::vector<fs::path> findHDF5Files(const fs::path &directory) const;

  CachedFile loadFile(const fs::path &path) const;

  json buildSessionResponse(
      const std::vector<std::shared_ptr<const CachedFile>> &files) const;

  std::optional<fs::path> databaseDirectory() const;

  static crow::response jsonResponse(const json &data, int status = 200);

  static crow::response errorResponse(const std::string &message, int status);

private:
  crow::SimpleApp app_;

  std::string host_;
  std::uint16_t port_;

  // Protects database_directory_, database_generation_,
  // and file_cache_.
  //
  // Never held during filesystem scanning or HDF5 reads.
  mutable std::mutex mutex_;
  mutable std::mutex hdf5_mutex_;

  // Prevents multiple /api/files requests from independently
  // loading the same measurements.
  //
  // This mutex does not protect database_directory_.
  // Directory changes can proceed while files are loading.
  mutable std::mutex scan_mutex_;

  std::optional<fs::path> database_directory_;

  // Incremented whenever the database directory changes.
  // Used to reject results from an outdated scan.
  std::uint64_t database_generation_ = 0;

  std::unordered_map<std::string, std::shared_ptr<const CachedFile>>
      file_cache_;
};

} // namespace fish_viewer
