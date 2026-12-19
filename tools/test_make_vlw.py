#!/usr/bin/env python3
"""Checks tools/make_vlw.py: VLW layout as LovyanGFX's VLWfont::loadFont reads it (big-endian int32s)."""
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import make_vlw  # noqa: E402

FONT = Path(__file__).parent / "fonts" / "Rajdhani-Bold.ttf"


def parse(data: bytes):
    count, _ver, size, _z, ascent, descent = struct.unpack(">6i", data[:24])
    glyphs = [struct.unpack(">7i", data[24 + 28 * i: 52 + 28 * i]) for i in range(count)]
    return count, size, ascent, descent, glyphs


def test_digits():
    data = make_vlw.build_vlw(FONT, 24, "0123456789%-")
    count, size, ascent, descent, glyphs = parse(data)
    assert count == 12 and size == 24 and ascent > 0 and descent >= 0
    codes = [g[0] for g in glyphs]
    assert codes == sorted(codes) and ord("%") in codes and ord("8") in codes
    bitmaps = sum(g[1] * g[2] for g in glyphs)  # height * width
    assert len(data) == 24 + 28 * count + bitmaps
    eight = glyphs[codes.index(ord("8"))]
    assert 10 <= eight[1] <= 24 and 0 < eight[2] <= eight[3] + 2 and eight[4] > 0  # h, w <= adv, dY above baseline


def test_default_set_has_dot_and_degree():
    data = make_vlw.build_vlw(FONT, 17, make_vlw.DEFAULT_CHARS)
    codes = [g[0] for g in parse(data)[4]]
    assert 0xB7 in codes and 0xB0 in codes and ord(" ") in codes and ord("~") in codes


def test_header_output(tmp=None):
    with tempfile.TemporaryDirectory() as d:
        tmp = Path(d) / "vlw_test.h"
        make_vlw.write_header(make_vlw.build_vlw(FONT, 24, "0123456789"), tmp, "kTest", "test")
        text = tmp.read_text()
    assert "static const uint8_t kTest[]" in text and "alignas(4)" in text


if __name__ == "__main__":
    for name, fn in list(globals().items()):
        if name.startswith("test_"):
            fn()
            print("ok", name)
