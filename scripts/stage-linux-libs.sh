#!/usr/bin/env bash

set -euo pipefail

BACKEND="${1:?Backend executable required}"
VCPKG_LIB_DIR="${2:?vcpkg library directory required}"
DEST_DIR="${3:?Destination directory required}"

mkdir -p "$DEST_DIR"

echo "[libs] Inspecting backend dependencies..."

while IFS='|' read -r soname path; do
  [[ -z "$soname" || -z "$path" ]] && continue

  case "$path" in
  "$VCPKG_LIB_DIR"/*)
    ;;
  *)
    continue
    ;;
  esac

  resolved="$(readlink -f "$path")"

  resolved_name="$(basename "$resolved")"

  echo "[libs] $soname"

  cp -L "$resolved" "$DEST_DIR/$resolved_name"

  if [[ "$soname" != "$resolved_name" ]]; then
    ln -sfn "$resolved_name" "$DEST_DIR/$soname"
  fi

done < <(
  ldd "$BACKEND" |
    awk '/=> \// {print $1 "|" $3}'
)

echo "[libs] Complete."
