#!/usr/bin/env python3
"""Capture the theme's demo screens from the Core2 and lay them out as one labelled PNG.

    python tools/demo_sheet.py /dev/cu.usbserial-XXXX docs/designs/hud-demo-screens.png
    python tools/demo_sheet.py PORT --theme neon --only demo2,settings0 --screens /tmp/shots
    python tools/demo_sheet.py PORT --theme hud,neon,classic --only demo2,view2 --screens /tmp/shots

All shots are taken over ONE serial connection, so the Core2 restarts once (opening the port resets it):
the script waits --listen seconds for the boot, then for each shot
sends its console commands (each demo shot starts with `demo N`, which resets the view and any held pulse) and
`shot`. `shot` draws the blink on and the Neon pulse at its resting level, so a demo shot comes out the same on
every run (the header's clock, device battery and next-poll time still change).
With several themes each theme's shots are taken in turn. At the end it sends `demo theme off` (after --theme), `ui view 0`
and `demo off` and closes the port, so the device is back on its real batteries and its saved theme
without another restart.

  --only a,b,...  shots to take (default: the nine sheet shots; the extra shots pulse2 (demo1 with the Neon
                  pulse held fully lit by `demo pulse 255`), settings0, settings1, alerts, pair
                  and splash (the startup screen, held 15 s by
                  `splash Joining WiFi`) are never on the sheet). The sheet is written only when all nine were
                  captured, and OUT may be left out when --only is given.
  --screens DIR   keep the individual PNGs (<shot>.png) in DIR instead of a temporary directory.
  --theme A,B,..  draw the shots in hud, neon, classic, meter, nixie and/or matrix (`demo theme NAME`, not saved on the device).
                  With more than one theme, --screens is required, the PNGs go to DIR/<theme>/<shot>.png and
                  no sheet is laid out (lay each one out afterwards with --from DIR/<theme>).
  --from DIR      skip the capture and lay out the PNGs already in DIR (same file names as SHOTS).

Needs pyserial and Pillow:  python3 -m venv .venv && .venv/bin/pip install pyserial pillow
"""
import argparse
import re
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

# (file name, console commands, caption). The first shot is the empty overview (`demo 0`: no batteries paired).
SHOTS = [
    ("empty", ["demo 0"], "No batteries paired"),
    ("demo1", ["demo 1"], "1 battery: charging, 87 %"),
    ("demo2", ["demo 2"], "2 batteries: 87 % and 42 %"),
    ("demo3", ["demo 3"], "3 batteries and an empty slot"),
    ("demo4", ["demo 4"], "4 batteries: ok, fair, LOW, NO LINK"),
    ("view2", ["demo 4", "ui view 2"], "Single view: discharging, 42 %"),
    ("view3", ["demo 4", "ui view 3"], "Single view: SOC low alert"),
    ("view4", ["demo 4", "ui view 4"], "Single view: no link"),
    ("cells", ["demo 4", "ui view 1 cells"], "Cells page (tap the gauge)"),
]
# Extra shots: captured with --only, never on the sheet. No shot shows the setup screen (`demo banner`): its
# screenshot is never committed.
MENU_SHOTS = [
    # `shot` draws the pulse at its resting level (as demo1 has it); pulse2 holds it fully lit (`demo pulse`).
    ("pulse2", ["demo 1", "demo pulse 255"], "Same as demo1 with the Neon pulse fully lit"),
    ("settings0", ["demo 2", "ui settings 0"], "Settings page 1"),
    ("settings1", ["demo 2", "ui settings 1"], "Settings page 2"),
    ("alerts", ["demo 2", "ui alerts"], "Alert limits"),
    ("pair", ["demo 2", "ui pair"], "Pair"),
    # Keep splash last: it holds the screen for 15 s (any `ui` or `demo` command, touch or button ends the hold).
    ("splash", ["splash Joining WiFi"], "Startup screen (held 15 s; any touch or button ends it)"),
]
THEMES = ("hud", "neon", "classic", "meter", "nixie", "matrix")
SECRET = re.compile(r"pass|pwd", re.IGNORECASE)  # never echo lines that may hold a password

COLS, SCALE, GAP, CAPTION_H, TITLE_H = 3, 2, 24, 40, 70
BG, FG, MUTED = (18, 18, 20), (230, 230, 235), (150, 150, 160)


class Device:
    """One serial session with the Core2 (opening it restarts the device once)."""

    def __init__(self, port: str, verbose: bool):
        import serial

        self.verbose = verbose
        self.s = serial.Serial()
        self.s.port, self.s.baudrate, self.s.timeout = port, 115200, 0.1
        self.s.dtr = False  # keep IO0 high: normal boot
        self.s.rts = False
        self.s.open()

    def drain(self, seconds: float) -> None:
        end = time.time() + seconds
        pending = b""
        while time.time() < end:
            data = self.s.read(4096)
            if data and self.verbose:
                *lines, pending = (pending + data).split(b"\n")
                for raw in lines:
                    line = raw.decode("utf-8", "replace").rstrip()
                    print("  | " + ("[hidden]" if SECRET.search(line) else line), file=sys.stderr)

    def send(self, cmd: str, wait: float) -> None:
        self.s.write((cmd + "\n").encode())
        self.drain(wait)

    def close(self) -> None:
        self.s.close()


def plan(names: list, themes: list) -> list:
    """(theme, shot) in capture order: each theme's shots in SHOTS + MENU_SHOTS order (splash last)."""
    order = [name for name, _, _ in SHOTS + MENU_SHOTS if name in names]
    return [(theme, name) for theme in themes for name in order]


def capture(port: str, names: list, out_dir: Path, themes: list, listen: float, wait: float, verbose: bool) -> list:
    """Take the named shots of each theme (None: the device's own) in one session; returns the (theme, name) pairs
    captured. With several themes each PNG goes to out_dir/<theme>/<name>.png, else to out_dir/<name>.png."""
    sys.path.insert(0, str(Path(__file__).parent))
    from screenshot import grab, write_png

    cmds_of = {name: cmds for name, cmds, _ in SHOTS + MENU_SHOTS}
    dev = Device(port, verbose)
    captured = []
    current = None  # the theme last sent with `demo theme`
    try:
        print(f"waiting {listen:.0f} s for the boot", flush=True)
        dev.drain(listen)
        for theme, name in plan(names, themes):
            if theme and theme != current:
                dev.send(f"demo theme {theme}", wait)
                current = theme
            for cmd in cmds_of[name]:
                dev.send(cmd, wait)
            label = f"{theme}/{name}" if len(themes) > 1 else name
            try:
                w, h, rows = grab(dev.s)
            except RuntimeError as e:
                print(f"{label}: {e}", file=sys.stderr)
                continue
            path = out_dir / theme / f"{name}.png" if len(themes) > 1 else out_dir / f"{name}.png"
            path.parent.mkdir(parents=True, exist_ok=True)
            write_png(path, w, h, rows)
            captured.append((theme, name))
            print(f"captured {label}.png", flush=True)
    finally:
        # Back to the saved theme, the main view and the real batteries, without another restart. `demo off` goes
        # last: it starts a real poll, which holds up any command after it.
        for cmd in (["demo theme off"] if current else []) + ["ui view 0", "demo off"]:
            dev.send(cmd, 1.5)
        dev.close()
    return captured


def layout(src: Path, out: Path, title: str) -> None:
    tiles = [(Image.open(src / f"{name}.png").convert("RGB"), caption) for name, _, caption in SHOTS]
    tw, th = tiles[0][0].width * SCALE, tiles[0][0].height * SCALE
    rows = (len(tiles) + COLS - 1) // COLS
    sheet = Image.new("RGB", (GAP + COLS * (tw + GAP), TITLE_H + rows * (CAPTION_H + th + GAP)), BG)
    d = ImageDraw.Draw(sheet)
    d.text((GAP, 18), title, fill=FG, font=ImageFont.load_default(size=30))
    font = ImageFont.load_default(size=22)
    for i, (img, caption) in enumerate(tiles):
        x = GAP + (i % COLS) * (tw + GAP)
        y = TITLE_H + (i // COLS) * (CAPTION_H + th + GAP)
        d.text((x, y + 8), caption, fill=MUTED, font=font)
        sheet.paste(img.resize((tw, th), Image.NEAREST), (x, y + CAPTION_H))  # NEAREST keeps the real pixels
    sheet.save(out, optimize=True)
    print(f"saved {out} ({sheet.width}x{sheet.height})")


def parse_args(argv=None) -> argparse.Namespace:
    """The command line, checked (argparse prints the problem and exits with 2 on a bad one). Adds .themes (the
    --theme list, [] without it), .names (the shots to take) and .title; with --from, .out is the sheet to write."""
    sheet_names = [name for name, _, _ in SHOTS]
    all_names = sheet_names + [name for name, _, _ in MENU_SHOTS]
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("port", nargs="?", help="serial port of the Core2 (not needed with --from)")
    ap.add_argument("out", nargs="?", help="the sheet PNG to write (optional with --only)")
    ap.add_argument("--from", dest="src", help="lay out PNGs already captured in this directory")
    ap.add_argument("--title", help="heading of the sheet")
    ap.add_argument("--only", help="comma-separated shots to take: " + ",".join(all_names))
    ap.add_argument("--screens", help="keep the individual PNGs in this directory")
    ap.add_argument("--theme", help="comma-separated themes to draw the shots in: " + ",".join(THEMES)
                    + " (not saved on the device; more than one needs --screens and lays out no sheet)")
    ap.add_argument("--listen", type=float, default=10.0, help="seconds to wait for the boot (default 10)")
    ap.add_argument("--wait", type=float, default=2.0, help="seconds to read after each command")
    ap.add_argument("-v", "--verbose", action="store_true", help="echo device output (password lines hidden)")
    a = ap.parse_args(argv)
    themes = [t.strip() for t in a.theme.split(",") if t.strip()] if a.theme else []
    bad = [t for t in themes if t not in THEMES]
    if bad or (a.theme and not themes):
        ap.error(f"unknown theme(s) {', '.join(bad) or repr(a.theme)}; choose from {', '.join(THEMES)}")
    if len(set(themes)) != len(themes):
        ap.error("a theme is given twice in --theme")
    one = themes[0] if len(themes) == 1 else None
    a.themes = themes
    a.title = a.title or (f"BMS Monitor: {one.upper()} theme, demo screens" if one else "BMS Monitor: demo screens")
    a.names = sheet_names

    if a.src:
        a.out = a.out or a.port  # --from needs no port: in `--from DIR OUT`, OUT is the first positional
        if not a.out:
            ap.error("give the sheet PNG to write: --from DIR OUT")
        return a
    if not a.port:
        ap.error("give the serial port, or --from DIR")
    if a.only:
        a.names = [n.strip() for n in a.only.split(",") if n.strip()]
        unknown = [n for n in a.names if n not in all_names]
        if unknown:
            ap.error(f"unknown shot(s) {', '.join(unknown)}; choose from {', '.join(all_names)}")
    elif not a.out and len(themes) <= 1:
        ap.error("give the sheet PNG to write, or --only")
    if len(themes) > 1:
        if not a.screens:
            ap.error("several themes need --screens DIR (the PNGs go to DIR/<theme>/<shot>.png)")
        if a.out:
            ap.error("several themes lay out no sheet: leave out OUT, then use --from DIR/<theme> OUT")
    return a


def main() -> None:
    a = parse_args()
    sheet_names = [name for name, _, _ in SHOTS]
    themes, names = a.themes, a.names
    one = themes[0] if len(themes) == 1 else None
    if a.src:
        layout(Path(a.src), Path(a.out), a.title)
        return

    with tempfile.TemporaryDirectory() as tmp:
        out_dir = Path(a.screens) if a.screens else Path(tmp)
        out_dir.mkdir(parents=True, exist_ok=True)
        captured = capture(a.port, names, out_dir, themes or [None], a.listen, a.wait, a.verbose)
        wanted = [(t, n) for t in themes or [None] for n in names]
        missing = [f"{t}/{n}" if len(themes) > 1 else n for t, n in wanted if (t, n) not in captured]
        if a.out:
            if all((one, n) in captured for n in sheet_names):
                layout(out_dir, Path(a.out), a.title + time.strftime("  (%Y-%m-%d)"))
            else:
                print(f"sheet not written: it needs all nine sheet shots ({', '.join(sheet_names)})", file=sys.stderr)
        if missing:
            sys.exit(f"not captured: {', '.join(missing)}")


if __name__ == "__main__":
    main()
