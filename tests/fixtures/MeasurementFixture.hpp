#pragma once

#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <xtensor/xarray.hpp>

#include "falcon-core/communications/HDF5Data.hpp"
#include "falcon-core/communications/voltage_states/DeviceVoltageState.hpp"
#include "falcon-core/communications/voltage_states/DeviceVoltageStates.hpp"
#include "falcon-core/generic/FArray.hpp"
#include "falcon-core/generic/Map.hpp"
#include "falcon-core/instrument_interfaces/names/InstrumentPort.hpp"
#include "falcon-core/math/Axes.hpp"
#include "falcon-core/math/arrays/ControlArray.hpp"
#include "falcon-core/math/arrays/LabelledArrays.hpp"
#include "falcon-core/math/arrays/LabelledMeasuredArray.hpp"
#include "falcon-core/math/domains/CoupledLabelledDomain.hpp"
#include "falcon-core/math/domains/LabelledDomain.hpp"
#include "falcon-core/physics/device_structures/Connection.hpp"
#include "falcon-core/physics/units/SymbolUnit.hpp"

namespace fish_viewer::testing {

namespace fs = std::filesystem;
namespace fc = falcon_core;

struct VoltageStateSpec {
  std::string connection_name;
  double voltage = 0.0;

  falcon_core::physics::units::SymbolUnitSP unit =
      falcon_core::physics::units::SymbolUnit::Volt();
};

struct SweepParameterSpec {
  std::string name;
  std::string connection_name;

  double start = 0.0;
  double stop = 1.0;

  falcon_core::physics::units::SymbolUnitSP unit =
      falcon_core::physics::units::SymbolUnit::Volt();

  bool increasing = true;
};

struct MeasuredRangeSpec {
  std::string name;
  std::string connection_name;

  std::vector<double> values;

  falcon_core::physics::units::SymbolUnitSP unit =
      falcon_core::physics::units::SymbolUnit::NanoAmpere();
};

struct MeasurementSpec {
  std::string filename = "measurement.hdf5";
  std::string title = "Test Measurement";
  std::string session_id = "test-session";

  int unique_id = 1;
  int timestamp = 1000;

  std::vector<int> dimensions = {3};

  std::vector<double> values = {10.0, 20.0, 30.0};

  std::vector<VoltageStateSpec> voltage_states;
  std::vector<std::vector<SweepParameterSpec>> sweep_parameters;
  std::vector<MeasuredRangeSpec> measured_ranges;
};

inline fs::path writeMeasurement(const fs::path &database_directory,
                                 const MeasurementSpec &spec) {
  using namespace fc::math;
  using namespace fc::math::arrays;
  using namespace fc::math::domains;
  using namespace fc::instrument_interfaces::names;
  using namespace fc::physics::device_structures;

  const fs::path output_path = database_directory / spec.filename;

  fs::create_directories(output_path.parent_path());

  if (spec.dimensions.empty() || spec.dimensions.size() > 2) {
    throw std::invalid_argument(
        "Test measurements must have one or two dimensions");
  }

  std::size_t expected_values = 1;

  for (const int dimension : spec.dimensions) {
    if (dimension <= 0) {
      throw std::invalid_argument("Measurement dimensions must be positive");
    }

    expected_values *= static_cast<std::size_t>(dimension);
  }

  if (spec.measured_ranges.empty() && spec.values.size() != expected_values) {

    throw std::invalid_argument("Measurement values do not match dimensions");
  }

  // ----------------------------------------------------------
  // Shape
  // ----------------------------------------------------------

  auto shape = std::make_shared<Axes<int>>(spec.dimensions);

  // ----------------------------------------------------------
  // Control domains
  // ----------------------------------------------------------

  std::vector<ControlArraySP> control_arrays;
  std::vector<CoupledLabelledDomainSP> coupled_domains;
  std::vector<fc::generic::MapSP<std::string, bool>> increasing_maps;
  for (std::size_t axis = 0; axis < spec.dimensions.size(); ++axis) {

    std::vector<SweepParameterSpec> parameters;

    if (axis < spec.sweep_parameters.size() &&
        !spec.sweep_parameters[axis].empty()) {

      parameters = spec.sweep_parameters[axis];

    } else {
      // Preserve the original default fixture behavior.
      parameters.push_back({"Vg" + std::to_string(axis + 1),
                            "P" + std::to_string(axis + 1), 0.0,
                            static_cast<double>(spec.dimensions[axis] - 1),
                            fc::physics::units::SymbolUnit::MilliVolt()});
    }

    std::vector<LabelledDomainSP> labelled_domains;
    auto increasing_map =
        std::make_shared<fc::generic::Map<std::string, bool>>();

    for (const auto &parameter : parameters) {
      if (parameter.connection_name.empty()) {
        throw std::invalid_argument("Sweep parameter '" + parameter.name +
                                    "' has no physical connection");
      }
      auto connection = Connection::PlungerGate(parameter.connection_name);
      std::shared_ptr<InstrumentPort> port;

      try {
        port = std::make_shared<InstrumentPort>(
            parameter.name, "test-instrument", Scope::Local, Access::ReadWrite,
            InstrumentCharacteristic::Source_Voltage, PortType::Knob,
            connection, Instrument::DC_Voltage_Source, parameter.unit);

      } catch (const std::exception &e) {
        throw std::runtime_error("Failed to construct InstrumentPort '" +
                                 parameter.name + "': " + e.what());
      }

      auto domain = std::make_shared<Domain>(parameter.start, parameter.stop);

      try {
        labelled_domains.push_back(LabelledDomain::from_port(
            domain->bounds(), port, domain->lesser_bound_contained(),
            domain->greater_bound_contained()));

      } catch (const std::exception &e) {
        throw std::runtime_error("Failed to construct LabelledDomain for '" +
                                 parameter.name + "': " + e.what());
      }
      const std::string increasing_key = parameter.connection_name.empty()
                                             ? parameter.name
                                             : parameter.connection_name;
      increasing_map->insert_or_assign(increasing_key, parameter.increasing);
    }

    coupled_domains.push_back(
        std::make_shared<CoupledLabelledDomain>(labelled_domains));
    increasing_maps.push_back(increasing_map);

    // Unit-domain data is represented per sweep dimension.
    // The coupled labels above describe the individual
    // physical control parameters.
    xt::xarray<double> control_values =
        xt::zeros<double>({static_cast<std::size_t>(spec.dimensions[axis])});

    for (int i = 0; i < spec.dimensions[axis]; ++i) {
      const double fraction =
          spec.dimensions[axis] > 1
              ? static_cast<double>(i) /
                    static_cast<double>(spec.dimensions[axis] - 1)
              : 0.0;

      control_values(i) = fraction;
    }

    control_arrays.push_back(std::make_shared<ControlArray>(control_values));
  }
  auto unit_domain = std::make_shared<Axes<ControlArray>>(control_arrays);
  auto domain_labels =
      std::make_shared<Axes<CoupledLabelledDomain>>(coupled_domains);
  auto increasing = std::make_shared<Axes<fc::generic::Map<std::string, bool>>>(
      increasing_maps);

  // ----------------------------------------------------------
  // Measured ranges
  // ----------------------------------------------------------

  std::vector<MeasuredRangeSpec> range_specs;

  if (!spec.measured_ranges.empty()) {
    range_specs = spec.measured_ranges;
  } else {
    // Preserve the existing default fixture behavior.
    range_specs.push_back({"sensor", "Sensor1", spec.values,
                           fc::physics::units::SymbolUnit::NanoAmpere()});
  }

  std::vector<LabelledMeasuredArraySP> measured_arrays;

  std::vector<std::size_t> xt_shape;

  for (const int dimension : spec.dimensions) {
    xt_shape.push_back(static_cast<std::size_t>(dimension));
  }

  for (const auto &range_spec : range_specs) {

    if (range_spec.values.size() != expected_values) {
      throw std::invalid_argument("Measured range '" + range_spec.name +
                                  "' has an incorrect number of values");
    }

    xt::xarray<double> measured_values = xt::zeros<double>(xt_shape);

    for (std::size_t i = 0; i < range_spec.values.size(); ++i) {
      measured_values.flat(i) = range_spec.values[i];
    }

    auto measured_array =
        std::make_shared<fc::generic::FArray<double>>(measured_values);

    auto sensor_connection =
        Connection::PlungerGate(range_spec.connection_name);

    auto sensor_port = InstrumentPort::Meter(
        range_spec.name, "test-instrument", sensor_connection,
        Instrument::Amnmeter, range_spec.unit);

    measured_arrays.push_back(
        std::make_shared<LabelledMeasuredArray>(measured_array, sensor_port));
  }

  auto ranges = LabelledArrays<LabelledMeasuredArray>::LabelledMeasuredArrays(
      measured_arrays);

  // ----------------------------------------------------------
  // Metadata
  // ----------------------------------------------------------

  auto metadata =
      std::make_shared<fc::generic::Map<std::string, std::string>>();

  metadata->insert_or_assign("session_id", spec.session_id);

  metadata->insert_or_assign("source", "fish-viewer-integration-test");
  if (!spec.voltage_states.empty()) {

    using fc::communications::voltage_states::DeviceVoltageState;
    using fc::communications::voltage_states::DeviceVoltageStates;

    auto states = std::make_shared<DeviceVoltageStates>();

    for (const auto &state_spec : spec.voltage_states) {

      auto connection = fc::physics::device_structures::Connection::PlungerGate(
          state_spec.connection_name);

      auto state = std::make_shared<DeviceVoltageState>(
          connection, state_spec.voltage, state_spec.unit);

      states->add_state(state);
    }

    metadata->insert_or_assign("device_voltage_states",
                               states->to_json_string());
  }

  // ----------------------------------------------------------
  // HDF5Data
  // ----------------------------------------------------------

  fc::communications::HDF5Data measurement(
      shape, unit_domain, domain_labels, increasing, ranges, metadata,
      spec.title, spec.unique_id, spec.timestamp);

  measurement.to_file(output_path.string());

  return output_path;
}

} // namespace fish_viewer::testing
