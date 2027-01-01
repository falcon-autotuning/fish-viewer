#include "fish_viewer/HDF5Adapter.hpp"

#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "falcon-core/autotuner_interfaces/contexts/AcquisitionContext.hpp"
#include "falcon-core/communications/voltage_states/DeviceVoltageStates.hpp"
#include "falcon-core/generic/FArray.hpp"
#include "falcon-core/generic/Map.hpp"
#include "falcon-core/generic/Song.hpp"
#include "falcon-core/math/Axes.hpp"
#include "falcon-core/math/arrays/LabelledArrays.hpp"
#include "falcon-core/math/domains/CoupledLabelledDomain.hpp"

namespace fish_viewer {

namespace {

std::optional<std::pair<double, std::string>>
parseVoltageMetadata(const std::string &value) {

  std::istringstream stream(value);

  double voltage = 0.0;
  std::string unit;

  if (!(stream >> voltage)) {
    return std::nullopt;
  }

  if (!(stream >> unit)) {
    unit = "V";
  }

  std::string extra;

  if (stream >> extra) {
    return std::nullopt;
  }

  if (!std::isfinite(voltage)) {
    return std::nullopt;
  }

  return std::make_pair(voltage, unit);
}

using json = nlohmann::json;

namespace fc = falcon_core;

using HDF5Data = fc::communications::HDF5Data;
using DeviceVoltageStates =
    fc::communications::voltage_states::DeviceVoltageStates;
using LabelledDomain = fc::math::domains::LabelledDomain;
using CoupledLabelledDomain = fc::math::domains::CoupledLabelledDomain;
using IncreasingMap = fc::generic::Map<std::string, bool>;
using IncreasingAxes = fc::math::AxesSP<IncreasingMap>;
using LabelledMeasuredArray = fc::math::arrays::LabelledMeasuredArray;
using AcquisitionContext =
    fc::autotuner_interfaces::contexts::AcquisitionContext;

// ============================================================
// Helpers
// ============================================================

json finiteNumber(double value) {
  if (!std::isfinite(value)) {
    return nullptr;
  }

  return value;
}

std::string unitSymbol(const fc::physics::units::SymbolUnitSP &unit,
                       const std::string &fallback = "") {
  return unit ? unit->symbol() : fallback;
}

// ============================================================
// Metadata
// ============================================================

json serializeMetadata(
    const std::shared_ptr<fc::generic::Map<std::string, std::string>>
        &metadata) {
  json result = json::object();

  if (!metadata) {
    return result;
  }

  const auto pairs = metadata->items();

  if (!pairs) {
    return result;
  }

  for (const auto &pair : pairs->items()) {
    if (!pair) {
      continue;
    }

    const std::string key = pair->first();
    const std::string value = pair->second();

    // Preserve strings unless they contain structured JSON.
    //
    // This is particularly useful for serialized
    // device_voltage_states.

    if (!value.empty()) {
      try {
        result[key] = json::parse(value);
        continue;
      } catch (const json::parse_error &) {
      }
    }

    result[key] = value;
  }

  return result;
}

// ============================================================
// Voltage states
// ============================================================

json serializeVoltageStates(
    const std::shared_ptr<fc::generic::Map<std::string, std::string>>
        &metadata) {
  json result = json::object();

  if (!metadata) {
    return result;
  }

  // ----------------------------------------------------------
  // First: deserialize Falcon's structured voltage states.
  // ----------------------------------------------------------

  if (metadata->contains("device_voltage_states")) {
    try {
      const std::string serialized = metadata->at("device_voltage_states");

      if (!serialized.empty()) {
        const auto states =
            fc::generic::Song::from_json_string<DeviceVoltageStates>(
                serialized);

        if (states) {
          const auto state_list = states->states();

          if (state_list) {
            for (const auto &state : state_list->items()) {
              if (!state || !state->connection()) {
                continue;
              }

              result[state->connection()->name()] = {
                  {"voltage", finiteNumber(state->voltage())},
                  {"unit", unitSymbol(state->unit(), "V")}};
            }
          }
        }
      }

    } catch (const std::exception &e) {
      std::cerr << "Failed to deserialize DeviceVoltageStates: " << e.what()
                << std::endl;
    }
  }

  // ----------------------------------------------------------
  // Second: support voltage.<connection> metadata.
  // ----------------------------------------------------------

  const auto pairs = metadata->items();

  if (!pairs) {
    return result;
  }

  constexpr std::string_view prefix = "voltage.";

  for (const auto &pair : pairs->items()) {
    if (!pair) {
      continue;
    }

    const std::string key = pair->first();

    if (key.rfind(prefix.data(), 0) != 0) {
      continue;
    }

    const std::string connection_name = key.substr(prefix.size());

    if (connection_name.empty()) {
      continue;
    }

    // Preserve structured voltage states if both
    // representations are available.
    if (result.contains(connection_name)) {
      continue;
    }

    const auto parsed = parseVoltageMetadata(pair->second());

    if (!parsed) {
      continue;
    }

    result[connection_name] = {{"voltage", parsed->first},
                               {"unit", parsed->second}};
  }

  return result;
}

// ============================================================
// Dimensions
// ============================================================

json serializeDimensions(const fc::math::AxesSP<int> &shape) {
  json result = json::object();

  if (!shape) {
    return result;
  }

  const auto dimensions = shape->items();

  for (std::size_t i = 0; i < dimensions.size(); ++i) {
    result["dim" + std::to_string(i)] = {{"int", dimensions[i]}};
  }

  return result;
}

// ============================================================
// Sweep domains
// ============================================================

json serializeLabelledDomain(
    const LabelledDomain &domain,
    const std::shared_ptr<IncreasingMap> &increasing_map) {

  const auto port = domain.port();

  if (!port) {
    throw std::runtime_error("LabelledDomain contains a null InstrumentPort");
  }

  const auto bounds = domain.bounds();

  const std::string instrument_port = port->default_name();

  json entry = {{"start", finiteNumber(bounds.first)},
                {"stop", finiteNumber(bounds.second)},
                {"unit", unitSymbol(port->units(), "V")},
                {"instrument_port", instrument_port},
                {"instrument", port->instrument_name()},
                {"connection", nullptr},
                {"increasing", nullptr}};

  // Preserve the physical device connection when available.
  try {
    const auto connection = port->pseudo_name();

    if (connection) {
      entry["connection"] = connection->name();
    }

  } catch (const std::runtime_error &) {
    // No pseudo name was configured.
  }

  // Preserve direction when it is explicitly available.
  const auto connection = port->pseudo_name();

  if (connection && increasing_map &&
      increasing_map->contains(connection->name())) {

    entry["increasing"] = increasing_map->at(connection->name());
  }

  return {{instrument_port, std::move(entry)}};
}

json serializeCoupledDomain(
    const CoupledLabelledDomain &domain,
    const std::shared_ptr<IncreasingMap> &increasing_map) {

  json labels = json::object();
  json label_order = json::array();

  for (const auto &labelled_domain : domain.domains()) {
    if (!labelled_domain) {
      continue;
    }

    const json entry =
        serializeLabelledDomain(*labelled_domain, increasing_map);

    for (auto it = entry.begin(); it != entry.end(); ++it) {
      labels[it.key()] = it.value();
      label_order.push_back(it.key());
    }
  }

  return {{"labels", std::move(labels)},
          {"label_order", std::move(label_order)}};
}

json serializeDomains(
    const fc::math::AxesSP<CoupledLabelledDomain> &domain_labels,
    const IncreasingAxes &increasing) {

  json result = json::object();

  if (!domain_labels) {
    return result;
  }

  const auto axes = domain_labels->items();

  for (std::size_t i = 0; i < axes.size(); ++i) {
    if (!axes[i]) {
      continue;
    }

    std::shared_ptr<IncreasingMap> increasing_map = nullptr;

    if (increasing && i < increasing->size()) {
      increasing_map = increasing->at(i);
    }

    result["dim" + std::to_string(i)] =
        serializeCoupledDomain(*axes[i], increasing_map);
  }

  return result;
}

// ============================================================
// Acquisition contexts
// ============================================================

std::string
acquisitionContextName(const std::shared_ptr<AcquisitionContext> &context,
                       std::size_t index) {
  if (!context) {
    return "range" + std::to_string(index);
  }

  const auto connection = context->connection();

  if (connection) {
    return connection->name();
  }

  return std::string(
      fc::instrument_interfaces::names::ToString(context->instrument_type()));
}

std::string
acquisitionContextUnit(const std::shared_ptr<AcquisitionContext> &context) {
  if (!context) {
    return "";
  }

  return unitSymbol(context->units());
}

// ============================================================
// Numerical arrays
// ============================================================

std::string serializeArrayValues(const fc::generic::FArray<double> &array) {
  std::ostringstream stream;

  stream << std::setprecision(17);

  const auto &values = array.data();

  bool first = true;

  for (const double value : values) {
    if (!first) {
      stream << ",";
    }

    first = false;

    if (std::isnan(value)) {
      stream << "NaN";
    } else if (std::isinf(value)) {
      stream << (value > 0 ? "Infinity" : "-Infinity");
    } else {
      stream << value;
    }
  }

  return stream.str();
}

json serializeUnitDomains(
    const fc::math::AxesSP<fc::math::arrays::ControlArray> &unit_domains) {

  json result = json::object();

  if (!unit_domains) {
    return result;
  }

  const auto axes = unit_domains->items();

  for (std::size_t i = 0; i < axes.size(); ++i) {
    const auto &axis = axes[i];

    if (!axis) {
      continue;
    }

    const auto shape = axis->shape();

    json shape_json = json::array();

    for (const auto dimension : shape) {
      shape_json.push_back(dimension);
    }

    result["dim" + std::to_string(i)] = {{"data", serializeArrayValues(*axis)},
                                         {"shape", std::move(shape_json)}};
  }

  return result;
}

// ============================================================
// Measured ranges
// ============================================================

json serializeMeasuredArray(const LabelledMeasuredArray &array) {
  const auto context = array.label();

  return {{"data", serializeArrayValues(array)},
          {"unit", acquisitionContextUnit(context)}};
}

json serializeRanges(
    const fc::math::arrays::LabelledArraysSP<LabelledMeasuredArray> &ranges) {
  json result = json::object();

  if (!ranges) {
    return result;
  }

  const auto arrays = ranges->items();

  for (std::size_t i = 0; i < arrays.size(); ++i) {
    const auto &array = arrays[i];

    if (!array) {
      continue;
    }

    const std::string label = acquisitionContextName(array->label(), i);

    if (result.contains(label)) {
      throw std::runtime_error("Duplicate measured range label: " + label);
    }

    result[label] = serializeMeasuredArray(*array);
  }

  return result;
}

} // anonymous namespace

// ============================================================
// HDF5Adapter
// ============================================================

HDF5Adapter::json HDF5Adapter::fromFile(const std::filesystem::path &path) {
  if (!std::filesystem::is_regular_file(path)) {
    throw std::runtime_error("HDF5 file does not exist: " + path.string());
  }

  const auto data = HDF5Data::from_file(path.string());

  if (!data) {
    throw std::runtime_error("HDF5Data::from_file returned nullptr: " +
                             path.string());
  }

  return toJson(*data);
}

HDF5Adapter::json HDF5Adapter::toJson(const HDF5Data &data) {
  json result = json::object();

  result["measurement_title"] = data.measurement_title();

  result["timestamp"] = data.timestamp();

  result["unique_id"] = data.unique_id();

  const auto metadata = data.metadata();

  result["metadata"] = serializeMetadata(metadata);

  result["dimensions"] = serializeDimensions(data.shape());

  result["domains"] = serializeDomains(data.domain_labels(), data.increasing());

  result["unit_domains"] = serializeUnitDomains(data.unit_domain());

  result["ranges"] = serializeRanges(data.ranges());

  try {
    result["voltage_states"] = serializeVoltageStates(metadata);

  } catch (const std::exception &e) {
    std::cerr << "Failed to deserialize device voltage states: " << e.what()
              << std::endl;

    result["voltage_states"] = json::object();
  }

  return result;
}

} // namespace fish_viewer
