"""Send console commands to the Core2 and print the replies.

Usage: serial_cmd.py PORT [--reset] [--listen S] [--wait S] "cmd" ["cmd" ...]
Run with /opt/homebrew/opt/platformio/libexec/bin/python (it has pyserial).
"""
import argparse
import sys
import time

import serial

ap = argparse.ArgumentParser()
ap.add_argument("port")
ap.add_argument("commands", nargs="*")
ap.add_argument("--wait", type=float, default=3.0, help="seconds to read after each command")
ap.add_argument("--listen", type=float, default=0.0, help="seconds to read before sending")
ap.add_argument("--reset", action="store_true", help="reset the board first")
a = ap.parse_args()

s = serial.Serial()
s.port, s.baudrate, s.timeout = a.port, 115200, 0.1
s.dtr = False  # keep IO0 high: normal boot
s.rts = False
s.open()
if a.reset:
    s.rts = True
    time.sleep(0.1)
    s.rts = False


def drain(seconds):
    end = time.time() + seconds
    while time.time() < end:
        data = s.read(4096)
        if data:
            sys.stdout.write(data.decode("utf-8", "replace"))
            sys.stdout.flush()


drain(a.listen)
for cmd in a.commands:
    s.write((cmd + "\n").encode())
    drain(a.wait)
s.close()
