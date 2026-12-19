"""Save the Core2 screen as a PNG.

Usage: screenshot.py PORT OUT.png [--listen S] [--wait S] ["cmd" ...]

Opening the serial port resets the Core2, so everything happens in ONE port
session: wait for boot (--listen), send each command and wait (--wait), then send
"shot" and decode the RGB565 rows it prints. Lines that are not screenshot rows
(boot messages, command output) are ignored.
Run with /opt/homebrew/opt/platformio/libexec/bin/python (it has pyserial).

grab() and write_png() are also used by demo_sheet.py, which takes many shots in one session.
"""
import argparse
import struct
import sys
import time
import zlib


def write_png(path, w, h, rows):
    """Write rows of packed 8-bit RGB pixels as a PNG (no Pillow needed)."""
    raw = b"".join(b"\x00" + r for r in rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def _row(line, w):
    """One dump row (w RGB565 values as 4 hex digits each) as RGB bytes, or None if it is not one."""
    if len(line) != w * 4:
        return None
    try:
        vals = [int(line[i : i + 4], 16) for i in range(0, len(line), 4)]
    except ValueError:
        return None
    px = bytearray()
    for v in vals:
        px += bytes([((v >> 11) & 0x1F) * 255 // 31, ((v >> 5) & 0x3F) * 255 // 63, (v & 0x1F) * 255 // 31])
    return bytes(px)


def grab(ser, timeout=90.0):
    """Send "shot" on an open port and decode the dump: returns (w, h, rows of RGB bytes).

    Lines are split here rather than with readline(): a 320-pixel row takes about 110 ms at 115200 baud,
    longer than the port's read timeout. Raises RuntimeError when the dump is incomplete.
    """
    ser.reset_input_buffer()
    ser.write(b"shot\n")
    w = h = None
    rows = []
    buf = b""
    deadline = time.time() + timeout
    while time.time() < deadline:
        data = ser.read(4096)
        if not data:
            continue
        *lines, buf = (buf + data).split(b"\n")
        for raw in lines:
            line = raw.decode("ascii", "replace").strip()
            if line.startswith("SHOT BEGIN"):
                _, _, ws, hs = line.split()
                w, h, rows = int(ws), int(hs), []
            elif line == "SHOT END":
                if not w or len(rows) != h:
                    raise RuntimeError(f"incomplete screenshot: {len(rows)} of {h or '?'} rows")
                return w, h, rows
            elif w:
                row = _row(line, w)
                if row is not None:
                    rows.append(row)
    raise RuntimeError(f"no SHOT END within {timeout:.0f} s ({len(rows)} of {h or '?'} rows)")


def main():
    import serial

    ap = argparse.ArgumentParser()
    ap.add_argument("port")
    ap.add_argument("out")
    ap.add_argument("commands", nargs="*")
    ap.add_argument("--listen", type=float, default=4.0, help="seconds to wait for boot")
    ap.add_argument("--wait", type=float, default=2.0, help="seconds to read after each command")
    a = ap.parse_args()

    s = serial.Serial()
    s.port, s.baudrate, s.timeout = a.port, 115200, 0.1
    s.dtr = False
    s.rts = False
    s.open()

    def drain(seconds):
        end = time.time() + seconds
        while time.time() < end:
            data = s.read(4096)
            if data:
                sys.stderr.write(data.decode("utf-8", "replace"))
                sys.stderr.flush()

    drain(a.listen)
    for cmd in a.commands:
        s.write((cmd + "\n").encode())
        drain(a.wait)
    try:
        w, h, rows = grab(s)
    except RuntimeError as e:
        sys.exit(str(e))
    finally:
        s.close()
    write_png(a.out, w, h, rows)
    print(f"saved {a.out}")


if __name__ == "__main__":
    main()
