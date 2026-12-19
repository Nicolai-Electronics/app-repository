#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Purpose: build the serial terminal app inside the official ESP-IDF container.
# Relation: wraps source/Makefile so the host only needs Docker.
# Output: source/build/tanmatsu/application.bin.
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
APP_ROOT="$(cd -- "$SCRIPT_DIR/.." && pwd)"
SRC_DIR="$APP_ROOT/source"

IDF_IMAGE="${IDF_IMAGE:-espressif/idf:v6.0.2}"
BUILD_DIR="${BUILD_DIR:-build/tanmatsu}"

if ! command -v docker >/dev/null 2>&1; then
    echo "docker not found; install Docker or build with ESP-IDF v6.0.2 locally" >&2
    exit 1
fi

mkdir -p "$SRC_DIR/$BUILD_DIR"

# Run as the invoking user so build artefacts stay editable on the host.
docker run --rm \
    --user "$(id -u):$(id -g)" \
    -e HOME=/tmp \
    -v "$APP_ROOT":/work \
    -w /work/source \
    "$IDF_IMAGE" \
    bash -lc ". /opt/esp/idf/export.sh >/dev/null && \
        idf.py -B '$BUILD_DIR' \
            -DDEVICE=tanmatsu \
            -DSDKCONFIG_DEFAULTS='sdkconfigs/general;sdkconfigs/tanmatsu' \
            -DSDKCONFIG=sdkconfig_tanmatsu \
            -DIDF_TARGET=esp32p4 \
            build"

echo "Built: $SRC_DIR/$BUILD_DIR/application.bin"
