#pragma once

#include <filesystem>
#include <nlohmann/json.hpp>

#include "falcon-core/communications/HDF5Data.hpp"

namespace fish_viewer {

class HDF5Adapter {
public:
  using json = nlohmann::json;

  static json fromFile(const std::filesystem::path &path);

  static json toJson(const falcon_core::communications::HDF5Data &data);
};

} // namespace fish_viewer
