#pragma once

#include <crow.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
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

  json buildSessionResponse(const std::vector<CachedFile> &files) const;

  std::optional<fs::path> databaseDirectory() const;

  static crow::response jsonResponse(const json &data, int status = 200);

  static crow::response errorResponse(const std::string &message, int status);

private:
  crow::SimpleApp app_;

  std::string host_;
  std::uint16_t port_;

  mutable std::mutex mutex_;

  std::optional<fs::path> database_directory_;

  std::unordered_map<std::string, CachedFile> file_cache_;
};

} // namespace fish_viewer
