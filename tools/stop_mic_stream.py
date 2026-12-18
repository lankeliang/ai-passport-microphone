#!/usr/bin/env python3
"""Stop the Passport microphone stream before a community screenshot capture.

Stop the Mac helper first (launchctl bootout ...), then run this against the free
serial port. It sends STOP, verifies the following STATUS reply, and leaves the
CDC port idle so the official publisher capture-screen sees the screenshot header
at the start of a line.
"""

import argparse
import sys
import time

import serial


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="/dev/cu.usbmodem… device port")
    parser.add_argument("--timeout", type=float, default=1.5)
    args = parser.parse_args()

    with serial.Serial(args.port, 115200, timeout=0.05, write_timeout=1) as stream:
        stream.reset_input_buffer()
        stream.reset_output_buffer()
        stream.write(b"STOP\n")
        stream.flush()
        time.sleep(0.25)
        stream.reset_input_buffer()
        stream.write(b"STATUS\n")
        stream.flush()
        deadline = time.monotonic() + args.timeout
        received = bytearray()
        while time.monotonic() < deadline:
            data = stream.read(4096)
            if data:
                received.extend(data)
                if b"streaming=0" in received:
                    print("Microphone stream stopped (streaming=0).")
                    return 0
        print("No streaming=0 STATUS reply; is the device and firmware correct?",
              file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
