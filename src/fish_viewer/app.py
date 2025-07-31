import glob
import os
import secrets
from pathlib import Path
from typing import Any

import h5py
from falcon_core.communications.hdf5.data import HDF5Data
from falcon_core.communications.voltage_states import (
    DeviceVoltageStates,
)
from flask import Flask, jsonify, request, send_from_directory, session
from flask_session import Session

file_data_cache: dict[str, Any] = {}

app_root = os.getenv("FISH_VIEWER_INSTALLATION_DIRECTORY")
assert app_root, "FISH_VIEWER_INSTALLATION_DIRECTORY environment variable is not set"
app = Flask(
    __name__,
    template_folder=Path(app_root).parent / "src" / "fish_viewer" / "templates",
    static_url_path="",
)
app.secret_key = secrets.token_hex(16)  # Generates a random 32-character hex string
app.config["SESSION_TYPE"] = "filesystem"
Session(app)


def find_hdf5_files(directory: Path) -> list[Path]:
    """Find all HDF5 files in directory and subdirectories."""
    try:
        return [Path(p) for p in glob.glob(f"{directory!s}/**/*.hdf5", recursive=True)]
        # app.logger.debug(f"here are the paths: {out}")
    except Exception as e:
        app.logger.error(f"Error finding HDF5 files: {e}")
        return []


@app.route("/api/set_database_directory", methods=["POST"])
def set_database_directory():
    data = request.get_json()
    database_directory = data.get("database_directory")

    # Store the directory in the session
    session["database_directory"] = database_directory
    os.environ["DATABASE_DIRECTORY"] = database_directory
    app.logger.debug(f"Session after setting: {session}")
    return jsonify(
        {"message": f"Database directory set successfully as {database_directory}"}
    ), 200


@app.route("/api/files")
def list_files():
    """Return list of available HDF5 files with metadata, sorted by timestamp."""
    global file_data_cache

    app.logger.debug(f"Session at list_files: {session}")  # Debugging line

    # database_directory = session.get("database_directory")
    database_directory = os.getenv("DATABASE_DIRECTORY")
    if not database_directory:
        return jsonify({"error": "Database directory not set"}), 430
    try:
        current_paths = {str(p) for p in find_hdf5_files(Path(database_directory))}
        cached_paths = set(file_data_cache.keys())

        new_paths = current_paths - cached_paths
        deleted_paths = cached_paths - current_paths

        for path in deleted_paths:
            del file_data_cache[path]

        for path_str in new_paths:
            try:
                f = Path(path_str)
                hdf5_data_obj = HDF5Data.from_file(f)
                data = hdf5_data_obj.to_dict()
                voltage_states: dict[str, Any] = {}
                metadata = data.get("metadata", "")
                session_id = "uncategorized"
                if metadata:
                    assert isinstance(metadata, dict)
                    session_id = metadata.get("session_id", "uncategorized")
                    device_voltage_states = metadata.get("device_voltage_states", "")
                    if device_voltage_states:
                        device_voltage_states = DeviceVoltageStates.from_json(
                            device_voltage_states
                        )

                        for state in device_voltage_states.states:
                            voltage_states[state.connection.name] = {
                                "voltage": state.voltage,
                                "unit": state.unit.symbol if state.unit else "V",
                            }

                file_data_cache[path_str] = {
                    "file_name": path_str,
                    "data": data,
                    "measurement_title": data.get("measurement_title", "Untitled"),
                    "timestamp": data.get("timestamp", 0),
                    "voltage_states": voltage_states,
                    "session_id": session_id,
                }
            except Exception as e:
                app.logger.error(f"Error processing new file {path_str}: {e}")

        all_file_data = list(file_data_cache.values())

        sessions = {}
        for file_info in all_file_data:
            sid = file_info["session_id"]
            if sid not in sessions:
                sessions[sid] = []
            sessions[sid].append(file_info)

        # Sort files within each session by timestamp (newest first)
        for sid in sessions:
            sessions[sid].sort(key=lambda x: x["timestamp"], reverse=True)

        # Create a list of sessions, sorted by the timestamp of the newest file in each session
        sorted_sessions = sorted(
            sessions.items(),
            key=lambda item: item[1][0]["timestamp"] if item[1] else 0,
            reverse=True,
        )

        # Enumerate sessions and format the output
        output_data = []
        session_counter = 1
        for session_id, files_in_session in sorted_sessions:
            if session_id == "uncategorized":
                session_name = "Uncategorized"
            else:
                session_name = f"Session {session_counter}"
                session_counter += 1

            output_data.append(
                {
                    "session_id": session_id,
                    "session_name": session_name,
                    "files": files_in_session,
                }
            )

        return jsonify(output_data)
    except Exception as e:
        app.logger.error(f"Error in list_files: {e}")  # Log the error
        return jsonify({"error": str(e)}), 500


@app.route("/api/data/<path:filename>")
def get_file_data(
    filename: str,
):
    """Return data from a specific HDF5 file."""
    database_directory = session.get("database_directory")
    if not database_directory:
        return jsonify({"error": "Database directory not set"}), 400

    try:
        file_path = Path(database_directory) / filename
        if not file_path.exists():
            return jsonify({"error": "File not found"}), 404

        with h5py.File(file_path, "r") as f:
            data = {}
            for key in f:
                if isinstance(f[key], h5py.Dataset):
                    # Load small datasets fully, just metadata for large ones
                    if f[key].size < 1000:  # Adjust threshold as needed
                        data[key] = f[key][()].tolist()
                    else:
                        data[key] = {
                            "shape": f[key].shape,
                            "dtype": str(f[key].dtype),
                            "size": f[key].size,
                        }
            return jsonify(data)
    except Exception as e:
        return jsonify({"error": str(e)}), 500


# Serve the main HTML file
@app.route("/")
def index():
    app.logger.debug("Serving the main HTML")
    if app.template_folder is None:
        msg = "The selected template folder does not exist"
        raise RuntimeError(msg)
    return send_from_directory(app.template_folder, "index.html")


# def log_hdf5_contents(group, parent_key=""):
#     """Recursively log the contents of an HDF5 group."""
#     for key in group.keys():
#         full_key = f"{parent_key}/{key}" if parent_key else key
#         item = group[key]
#
#         if isinstance(item, h5py.Dataset):
#             print(f"Dataset: {full_key}, Data: {item[()]}")
#         elif isinstance(item, h5py.Group):
#             print(f"Group: {full_key}")
#             log_hdf5_contents(
#                 item, full_key
#             )  # Recursively log the contents of the group
#         else:
#             print(f"{full_key} is an unsupported type.")


def main():
    """Entry point to run the Flask web server."""
    print("The main of the flask app has been entered")
    print(f"The current working directory is {Path.cwd()}")
    app.run(debug=True, host="0.0.0.0", port=5002)


if __name__ == "__main__":
    main()
