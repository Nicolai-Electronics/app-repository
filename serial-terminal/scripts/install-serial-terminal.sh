#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Purpose: install and start the serial terminal on Tanmatsu through BadgeLink.
# Relation: consumes the application.bin produced by build-serial-terminal.sh
# or the packaged copy in release/.
# Prerequisite: launcher in BadgeLink mode and the badgelink CLI available
# (https://github.com/badgeteam/esp32-component-badgelink).
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
APP_ROOT="$(cd -- "$SCRIPT_DIR/.." && pwd)"
SRC_DIR="$APP_ROOT/source"
APP_BIN="${APP_BIN:-}"

# Prefer a fresh local build; fall back to the packaged binary in release/.
if [[ -z "$APP_BIN" ]]; then
    if [[ -f "$SRC_DIR/build/tanmatsu/application.bin" ]]; then
        APP_BIN="$SRC_DIR/build/tanmatsu/application.bin"
    else
        APP_BIN="$APP_ROOT/release/application.bin"
    fi
fi

BADGELINK="${BADGELINK:-badgelink}"

if [[ ! -f "$APP_BIN" ]]; then
    echo "Missing $APP_BIN; run ./scripts/build-serial-terminal.sh first" >&2
    exit 1
fi
if ! command -v "$BADGELINK" >/dev/null 2>&1 && [[ ! -x "$BADGELINK" ]]; then
    echo "BadgeLink CLI not found. Set BADGELINK=/path/to/badgelink/tools/badgelink.sh" >&2
    exit 1
fi

"$BADGELINK" appfs upload serialterminal "Serial terminal" 13 "$APP_BIN"
"$BADGELINK" start serialterminal
echo "Serial terminal uploaded and start requested"
