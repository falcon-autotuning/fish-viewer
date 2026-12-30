#include "fish_viewer/Server.hpp"
#include "fish_viewer/HDF5Adapter.hpp"
#include <H5Cpp.h>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <hdf5.h>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

namespace fish_viewer {

void printHDF5ThreadSafety() {

  hbool_t is_threadsafe = 0;

  const herr_t status = H5is_library_threadsafe(&is_threadsafe);

  if (status < 0) {

    std::cerr << "Unable to determine HDF5 thread safety" << std::endl;

    return;
  }

  std::cout << "HDF5 library thread safety: "
            << (is_threadsafe ? "enabled" : "disabled") << std::endl;
}

Server::Server(std::string host, std::uint16_t port)
    : host_(std::move(host)), port_(port) {

  if (const char *directory = std::getenv("DATABASE_DIRECTORY")) {

    if (*directory != '\0') {
      database_directory_ = fs::path(directory);
    }
  }

  registerRoutes();
}

void Server::run() {

  std::cout << "Starting fish-viewer backend at http://" << host_ << ":"
            << port_ << std::endl;

  printHDF5ThreadSafety();

  app_.bindaddr(host_).port(port_).multithreaded().run();
}

void Server::stop() { app_.stop(); }

void Server::registerRoutes() {

  CROW_ROUTE(app_, "/api/health")
  ([this]() { return handleHealth(); });

  CROW_ROUTE(app_, "/api/set_database_directory")
      .methods(crow::HTTPMethod::POST)([this](const crow::request &request) {
        return handleSetDatabaseDirectory(request);
      });

  CROW_ROUTE(app_, "/api/files")
  ([this]() { return handleListFiles(); });

  CROW_ROUTE(app_, "/api/data/<path>")
  ([this](const std::string &filename) { return handleGetFileData(filename); });

  CROW_ROUTE(app_, "/")
  ([this]() { return handleIndex(); });
}

crow::response Server::jsonResponse(const json &data, int status) {
  crow::response response(status, data.dump());

  response.set_header("Content-Type", "application/json");

  return response;
}

crow::response Server::errorResponse(const std::string &message, int status) {
  return jsonResponse({{"error", message}}, status);
}

crow::response Server::handleHealth() {
  return jsonResponse({{"status", "ok"}, {"service", "fish-viewer"}});
}

std::optional<fs::path> Server::databaseDirectory() const {

  std::lock_guard<std::mutex> lock(mutex_);

  return database_directory_;
}

crow::response
Server::handleSetDatabaseDirectory(const crow::request &request) {
  try {
    const json body = json::parse(request.body);

    if (!body.is_object() || !body.contains("database_directory") ||
        !body["database_directory"].is_string()) {

      return errorResponse("database_directory must be a string", 400);
    }

    const std::string directory_string =
        body["database_directory"].get<std::string>();

    if (directory_string.empty()) {
      return errorResponse("Database directory cannot be empty", 400);
    }

    const fs::path directory =
        fs::weakly_canonical(fs::absolute(directory_string));

    if (!fs::exists(directory)) {
      return errorResponse("Database directory does not exist", 400);
    }

    if (!fs::is_directory(directory)) {
      return errorResponse("Selected path is not a directory", 400);
    }

    {
      std::lock_guard<std::mutex> lock(mutex_);

      database_directory_ = directory;

      ++database_generation_;

      file_cache_.clear();
    }

    std::cout << "Database directory set to: " << directory << std::endl;

    return jsonResponse({{"message", "Database directory set successfully as " +
                                         directory.string()}});

  } catch (const std::exception &e) {
    return errorResponse(e.what(), 400);
  }
}

std::vector<fs::path> Server::findHDF5Files(const fs::path &directory) const {

  std::vector<fs::path> files;

  if (!fs::exists(directory) || !fs::is_directory(directory)) {
    return files;
  }

  const auto options = fs::directory_options::skip_permission_denied;

  std::error_code ec;

  fs::recursive_directory_iterator iterator(directory, options, ec);

  const fs::recursive_directory_iterator end;

  while (iterator != end) {

    if (ec) {
      ec.clear();
      iterator.increment(ec);
      continue;
    }

    const auto &entry = *iterator;

    std::error_code file_ec;

    if (entry.is_regular_file(file_ec)) {

      const std::string extension = entry.path().extension().string();

      if (extension == ".h5" || extension == ".hdf5") {

        files.push_back(entry.path());
      }
    }

    iterator.increment(ec);
  }

  return files;
}

CachedFile Server::loadFile(const fs::path &path) const {

  CachedFile file;

  file.path = path;
  file.last_modified = fs::last_write_time(path);
  file.file_size = fs::file_size(path);

  {
    std::lock_guard<std::mutex> lock(hdf5_mutex_);
    file.data = HDF5Adapter::fromFile(path);
  }

  if (!file.data.is_object()) {
    throw std::runtime_error("HDF5 adapter did not return a JSON object");
  }

  file.measurement_title =
      file.data.value("measurement_title", std::string("Untitled"));

  if (file.data.contains("timestamp") && file.data["timestamp"].is_number()) {
    file.timestamp = file.data["timestamp"].get<double>();
  }

  if (file.data.contains("metadata") && file.data["metadata"].is_object()) {

    const auto &metadata = file.data["metadata"];

    if (metadata.contains("session_id") && metadata["session_id"].is_string()) {
      file.session_id = metadata["session_id"].get<std::string>();
    }
  }

  if (file.data.contains("voltage_states") &&
      file.data["voltage_states"].is_object()) {
    file.voltage_states = file.data["voltage_states"];
  }

  return file;
}

json Server::buildSessionResponse(
    const std::vector<std::shared_ptr<const CachedFile>> &files) const {

  using FilePtr = std::shared_ptr<const CachedFile>;

  std::map<std::string, std::vector<FilePtr>> sessions;

  for (const auto &file : files) {
    sessions[file->session_id].push_back(file);
  }

  struct SessionGroup {
    std::string id;
    std::vector<FilePtr> files;
    double newest_timestamp;
    fs::file_time_type newest_modified;
  };

  std::vector<SessionGroup> groups;

  for (auto &[session_id, session_files] : sessions) {

    std::sort(session_files.begin(), session_files.end(),
              [](const FilePtr &a, const FilePtr &b) {
                if (a->timestamp != b->timestamp) {
                  return a->timestamp > b->timestamp;
                }

                // Break timestamp collisions using file modification time.
                if (a->last_modified != b->last_modified) {
                  return a->last_modified > b->last_modified;
                }

                // Deterministic ordering when both timestamps and mtimes match.
                return a->path.string() < b->path.string();
              });

    const double newest_timestamp =
        session_files.empty() ? 0.0 : session_files.front()->timestamp;
    const auto newest_modified = session_files.empty()
                                     ? fs::file_time_type::min()
                                     : session_files.front()->last_modified;

    groups.push_back({session_id, std::move(session_files), newest_timestamp,
                      newest_modified});
  }

  std::sort(groups.begin(), groups.end(),
            [](const SessionGroup &a, const SessionGroup &b) {
              if (a.newest_timestamp != b.newest_timestamp) {
                return a.newest_timestamp > b.newest_timestamp;
              }

              if (a.newest_modified != b.newest_modified) {
                return a.newest_modified > b.newest_modified;
              }

              return a.id < b.id;
            });

  json output = json::array();

  int session_counter = 1;

  for (const auto &group : groups) {

    const std::string session_name =
        group.id == "uncategorized"
            ? "Uncategorized"
            : "Session " + std::to_string(session_counter++);

    json session_files = json::array();

    for (const auto &file : group.files) {

      session_files.push_back({{"file_name", file->path.string()},
                               {"data", file->data},
                               {"measurement_title", file->measurement_title},
                               {"timestamp", file->timestamp},
                               {"voltage_states", file->voltage_states},
                               {"session_id", file->session_id}});
    }

    output.push_back({{"session_id", group.id},
                      {"session_name", session_name},
                      {"files", std::move(session_files)}});
  }

  return output;
}

crow::response Server::handleListFiles() {

  try {

    // Prevent redundant concurrent cache refreshes.
    std::unique_lock<std::mutex> scan_lock(scan_mutex_);

    using FilePtr = std::shared_ptr<const CachedFile>;

    using FileCache = std::unordered_map<std::string, FilePtr>;

    // --------------------------------------------------------
    // Phase 1: Snapshot shared state
    // --------------------------------------------------------

    std::optional<fs::path> directory;
    std::uint64_t generation = 0;
    FileCache working_cache;

    {
      std::lock_guard<std::mutex> lock(mutex_);

      directory = database_directory_;
      generation = database_generation_;

      if (!directory) {
        return errorResponse("Database directory not set", 400);
      }

      // Copies shared_ptr objects, not measurement JSON.
      working_cache = file_cache_;
    }

    // --------------------------------------------------------
    // Phase 2: Scan filesystem without holding mutex_
    // --------------------------------------------------------

    const auto paths = findHDF5Files(*directory);

    std::set<std::string> current_paths;

    for (const auto &path : paths) {
      current_paths.insert(path.string());
    }

    // Remove deleted files from the working snapshot.
    for (auto it = working_cache.begin(); it != working_cache.end();) {

      if (!current_paths.contains(it->first)) {
        it = working_cache.erase(it);
      } else {
        ++it;
      }
    }

    // --------------------------------------------------------
    // Phase 3: Load new or modified files
    // --------------------------------------------------------

    for (const auto &path : paths) {

      const std::string key = path.string();

      try {

        const auto modified = fs::last_write_time(path);
        const auto size = fs::file_size(path);

        const auto cached = working_cache.find(key);

        const bool needs_reload = cached == working_cache.end() ||
                                  cached->second->last_modified != modified ||
                                  cached->second->file_size != size;

        if (!needs_reload) {
          continue;
        }

        // Expensive HDF5 operation occurs without mutex_.
        CachedFile loaded = loadFile(path);

        // Publish an immutable measurement object.
        FilePtr new_file =
            std::make_shared<const CachedFile>(std::move(loaded));

        working_cache.insert_or_assign(key, std::move(new_file));

      } catch (const H5::Exception &e) {

        std::cerr << "HDF5 error processing file " << path << ": "
                  << e.getDetailMsg() << std::endl;

      } catch (const std::exception &e) {

        std::cerr << "Error processing file " << path << ": " << e.what()
                  << std::endl;
      }
    }

    // --------------------------------------------------------
    // Phase 4: Construct response snapshot
    // --------------------------------------------------------

    std::vector<FilePtr> results;

    results.reserve(working_cache.size());

    for (const auto &[path, file] : working_cache) {
      results.push_back(file);
    }

    // --------------------------------------------------------
    // Phase 5: Commit updated cache
    // --------------------------------------------------------

    {
      std::lock_guard<std::mutex> lock(mutex_);

      if (database_generation_ != generation) {

        return errorResponse("Database directory changed during scan", 409);
      }

      // Constant-time map swap.
      file_cache_.swap(working_cache);
    }

    // Other requests can now refresh the cache.
    scan_lock.unlock();

    // JSON serialization happens outside both mutexes.
    return jsonResponse(buildSessionResponse(results));

  } catch (const H5::Exception &e) {

    std::cerr << "HDF5 error listing files: " << e.getDetailMsg() << std::endl;

    return errorResponse("Failed to read HDF5 data", 500);

  } catch (const std::exception &e) {

    std::cerr << "Error listing files: " << e.what() << std::endl;

    return errorResponse(e.what(), 500);
  }
}

crow::response Server::handleGetFileData(const std::string &filename) {
  const auto directory = databaseDirectory();

  if (!directory) {
    return errorResponse("Database directory not set", 400);
  }

  try {
    const fs::path root = fs::weakly_canonical(*directory);

    const fs::path requested = fs::weakly_canonical(root / filename);

    // Verify containment by path components, not by
    // string prefix. This also rejects traversal and
    // symlink escapes.
    auto root_it = root.begin();
    auto requested_it = requested.begin();

    for (; root_it != root.end(); ++root_it, ++requested_it) {

      if (requested_it == requested.end() || *root_it != *requested_it) {

        return errorResponse("Invalid file path", 403);
      }
    }

    if (!fs::is_regular_file(requested)) {
      return errorResponse("File not found", 404);
    }

    const std::string extension = requested.extension().string();

    if (extension != ".h5" && extension != ".hdf5") {

      return errorResponse("Unsupported file type", 400);
    }

    json data;
    {
      std::lock_guard<std::mutex> lock(hdf5_mutex_);
      data = HDF5Adapter::fromFile(requested);
    }
    return jsonResponse(data);

  } catch (const H5::Exception &e) {
    std::cerr << "HDF5 error reading file: " << e.getDetailMsg() << std::endl;

    return errorResponse("Failed to read HDF5 file", 500);

  } catch (const std::exception &e) {
    return errorResponse(e.what(), 500);
  }
}

crow::response Server::handleIndex() {

  const char *installation = std::getenv("FISH_VIEWER_INSTALLATION_DIRECTORY");

  if (!installation || *installation == '\0') {
    return errorResponse("FISH_VIEWER_INSTALLATION_DIRECTORY is not set", 500);
  }

  const fs::path html_path = fs::path(installation) / "frontend" / "index.html";

  std::ifstream file(html_path, std::ios::binary);

  if (!file) {
    return errorResponse("index.html not found: " + html_path.string(), 404);
  }

  const std::string content{std::istreambuf_iterator<char>{file},
                            std::istreambuf_iterator<char>{}};

  crow::response response(200, content);

  response.set_header("Content-Type", "text/html; charset=utf-8");

  return response;
}

} // namespace fish_viewer
