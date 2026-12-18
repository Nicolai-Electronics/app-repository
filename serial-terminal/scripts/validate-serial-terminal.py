#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Purpose: capture the Tanmatsu USB-C console and drive the serial terminal app.
# Relation: talks to the app's host_console command channel (TX:, HEX:, STATUS)
# and records RX/TX lines for validation evidence.
import argparse
import sys
import time

import serial


def main() -> int:
    parser = argparse.ArgumentParser(description="Capture Tanmatsu serial terminal console")
    parser.add_argument("--port", default="/dev/ttyACM0", help="USB-Serial/JTAG tty of the ESP32-P4")
    parser.add_argument("--seconds", type=float, default=30.0, help="capture duration")
    parser.add_argument("--send", action="append", default=[], help="console command to send, repeatable")
    parser.add_argument("--log", help="also append console output to this file")
    args = parser.parse_args()

    log_file = open(args.log, "a", encoding="utf-8") if args.log else None
    start = time.monotonic()

    try:
        with serial.Serial(args.port, 115200, timeout=0.2) as port:
            print(f"capturing {args.port} for {args.seconds:.0f}s", file=sys.stderr)
            sent = False
            while time.monotonic() - start < args.seconds:
                if not sent and time.monotonic() - start > 1.0:
                    for command in args.send:
                        port.write((command + "\n").encode())
                        port.flush()
                    sent = True
                data = port.read(4096)
                if not data:
                    continue
                text = data.decode("utf-8", errors="replace")
                sys.stdout.write(text)
                sys.stdout.flush()
                if log_file:
                    log_file.write(text)
                    log_file.flush()
    except serial.SerialException as exc:
        print(f"serial error: {exc}", file=sys.stderr)
        return 1
    finally:
        if log_file:
            log_file.close()

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
