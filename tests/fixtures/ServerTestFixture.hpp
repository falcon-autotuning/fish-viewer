#pragma once

#include "fish_viewer/Server.hpp"
#include <asio.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>

namespace fish_viewer::testing {

namespace fs = std::filesystem;

using json = nlohmann::json;

struct HttpResult {
  unsigned status = 0;
  std::string body;
  std::string content_type;

  json jsonBody() const { return json::parse(body); }
};

class ServerTestFixture : public ::testing::Test {
protected:
  static constexpr std::uint16_t kPort = 18502;

  fs::path temporary_directory_;
  fs::path database_directory_;
  fs::path installation_directory_;

  std::unique_ptr<fish_viewer::Server> server_;
  std::thread server_thread_;

  void SetUp() override {
    const auto timestamp =
        std::chrono::steady_clock::now().time_since_epoch().count();

    const auto random_value = std::random_device{}();

    temporary_directory_ =
        fs::temp_directory_path() /
        ("fish-viewer-server-test-" + std::to_string(timestamp) + "-" +
         std::to_string(random_value));

    database_directory_ = temporary_directory_ / "database";

    installation_directory_ = temporary_directory_ / "installation";

    fs::create_directories(database_directory_);
    fs::create_directories(installation_directory_);

    // Ensure tests begin without an inherited database.
    //
    // This assumes tests are not executing concurrently
    // inside the same process.
#ifdef _WIN32
    _putenv_s("DATABASE_DIRECTORY", "");
#else
    unsetenv("DATABASE_DIRECTORY");
#endif

    server_ = std::make_unique<fish_viewer::Server>("127.0.0.1", kPort);

    server_thread_ = std::thread([this]() { server_->run(); });

    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);

    bool ready = false;

    while (std::chrono::steady_clock::now() < deadline) {
      try {
        const auto response = get("/api/health");

        if (response.status == 200) {
          ready = true;
          break;
        }
      } catch (...) {
      }

      std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }

    if (!ready) {
      stopServer();

      throw std::runtime_error("Crow server failed to become ready");
    }
  }

  void TearDown() override {
    stopServer();

    std::error_code ec;
    fs::remove_all(temporary_directory_, ec);
  }

  void stopServer() {
    if (server_) {
      server_->stop();
    }

    if (server_thread_.joinable()) {
      server_thread_.join();
    }

    server_.reset();
  }

  HttpResult request(const std::string &method, const std::string &target,
                     const std::optional<json> &body = std::nullopt) const {
    asio::io_context context;

    asio::ip::tcp::resolver resolver(context);

    asio::ip::tcp::socket socket(context);

    const auto endpoints = resolver.resolve("127.0.0.1", std::to_string(kPort));

    asio::connect(socket, endpoints);

    std::string request_body;

    if (body.has_value()) {
      request_body = body->dump();
    }

    std::ostringstream request_stream;

    request_stream << method << " " << target << " HTTP/1.1\r\n"
                   << "Host: 127.0.0.1\r\n"
                   << "Connection: close\r\n";

    if (body.has_value()) {
      request_stream << "Content-Type: application/json\r\n"
                     << "Content-Length: " << request_body.size() << "\r\n";
    }

    request_stream << "\r\n" << request_body;

    const std::string request_text = request_stream.str();

    asio::write(socket, asio::buffer(request_text));

    asio::streambuf response_buffer;

    asio::error_code ec;

    asio::read(socket, response_buffer, ec);

    if (ec != asio::error::eof && ec) {
      throw std::runtime_error("HTTP read failed: " + ec.message());
    }

    std::istream response_stream(&response_buffer);

    std::string http_version;
    unsigned status_code = 0;
    std::string status_message;

    response_stream >> http_version >> status_code;

    std::getline(response_stream, status_message);

    HttpResult result;

    result.status = status_code;

    std::string header_line;

    while (std::getline(response_stream, header_line)) {
      if (header_line == "\r" || header_line.empty()) {
        break;
      }

      const std::string prefix = "Content-Type:";

      if (header_line.rfind(prefix, 0) == 0) {
        result.content_type = header_line.substr(prefix.size());

        while (!result.content_type.empty() &&
               result.content_type.front() == ' ') {
          result.content_type.erase(result.content_type.begin());
        }
      }
    }

    result.body = std::string(std::istreambuf_iterator<char>(response_stream),
                              std::istreambuf_iterator<char>());

    return result;
  }

  HttpResult get(const std::string &target) const {
    return request("GET", target);
  }

  HttpResult post(const std::string &target, const json &body) const {
    return request("POST", target, std::optional<json>(body));
  }

  HttpResult setDatabaseDirectory(const fs::path &directory) const {
    return post("/api/set_database_directory",
                {{"database_directory", directory.string()}});
  }

  fs::path createDirectory(const std::string &relative_path) {
    const auto path = database_directory_ / relative_path;

    fs::create_directories(path);

    return path;
  }

  fs::path createTextFile(const std::string &relative_path,
                          const std::string &contents) {
    const auto path = database_directory_ / relative_path;

    fs::create_directories(path.parent_path());

    std::ofstream output(path, std::ios::binary);

    if (!output) {
      throw std::runtime_error("Failed to create test file: " + path.string());
    }

    output << contents;

    return path;
  }
};

} // namespace fish_viewer::testing
