#!/usr/bin/env python3
"""Build a self-contained HTML page of battery graphs from the Core2's CSV logs.

Usage: graphs.py [SOURCE ...] [-o OUT.html]

SOURCE is an SD card root (bms-monitor/logs/*.csv and bms-monitor/config.ini are used),
a logs folder, or CSV files. With no SOURCE the card mounted at /Volumes/*/bms-monitor/logs
is used. The card is only read, never written: an OUT on the card is refused.

From config.ini only [alerts] soc_low_pct, cell_low_v, cell_high_v, cell_spread_mv,
temp_high_c and [display] temp_unit are read (the file also holds WiFi and MQTT passwords,
which are never read, printed or embedded). Standard library only; no network.
"""
import argparse
import csv
import glob
import io
import json
import math
import os
import re
import sys
from datetime import datetime, timedelta, timezone

DEFAULT_LIMITS = {"socLow": 20, "cellLow": 3.00, "cellHigh": 3.65, "spreadHigh": 100, "tempHigh": 50}
DEFAULT_OUT = "bms-graphs.html"


class GraphsError(Exception):
    pass


# ---- config.ini (only the keys the page needs) ----
def _ini_value(raw):
    """Mirror the device's Ini::parseValue: "quoted", or plain with an inline '; comment'."""
    v = raw.strip()
    if v.startswith('"'):
        close = v.rfind('"')
        if close > 0:
            return v[1:close]
    for i in range(1, len(v)):
        if v[i] == ";" and v[i - 1].isspace():
            return v[:i].strip()
    return v


def _wanted(section, key):
    return (section, key) in {("alerts", k) for k in
                              ("soc_low_pct", "cell_low_v", "cell_high_v", "cell_spread_mv", "temp_high_c")} \
        or (section, key) == ("display", "temp_unit")


def _to_int(s, default):
    return int(s) if re.fullmatch(r"[+-]?\d+", s) else default


def _to_float(s, default):
    if re.fullmatch(r"[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?", s):
        v = float(s)
        if math.isfinite(v):
            return v
    return default


def parse_config(text):
    """Return (limits, temp_unit) from config.ini text, with the device's defaults and clamps."""
    vals = {}
    section = ""
    for line in (text or "").lstrip("\ufeff").split("\n"):  # like Ini.cpp: only "\n" ends a line
        t = line.strip()
        if not t or t[0] in ";#":
            continue
        if t[0] == "[":
            close = t.find("]")
            section = t[1:close if close >= 0 else None].strip().lower()
            continue
        if "=" not in t:
            continue
        key, raw = t.split("=", 1)
        key = key.strip().lower()
        if _wanted(section, key):  # nothing else (passwords!) is ever kept
            vals[(section, key)] = _ini_value(raw)
    d = DEFAULT_LIMITS
    g = lambda k: vals.get(("alerts", k), "")
    lim = {
        "socLow": min(100, max(0, _to_int(g("soc_low_pct"), d["socLow"]))),
        "cellLow": min(4.5, max(2.0, _to_float(g("cell_low_v"), d["cellLow"]))),
        "cellHigh": min(4.5, max(2.0, _to_float(g("cell_high_v"), d["cellHigh"]))),
        "spreadHigh": min(1000, max(5, _to_int(g("cell_spread_mv"), d["spreadHigh"]))),
        "tempHigh": min(100, max(0, _to_int(g("temp_high_c"), d["tempHigh"]))),
    }
    if lim["cellLow"] >= lim["cellHigh"]:
        lim["cellLow"], lim["cellHigh"] = d["cellLow"], d["cellHigh"]
    unit = "F" if vals.get(("display", "temp_unit"), "").lower() == "f" else "C"
    return lim, unit


# ---- finding the files ----
class Found:
    def __init__(self, csvs, config, card_roots):
        self.csvs, self.config, self.card_roots = csvs, config, card_roots
        self.unsynced = []


def find_cards(volumes="/Volumes"):
    return sorted(os.path.dirname(os.path.dirname(p))
                  for p in glob.glob(os.path.join(volumes, "*", "bms-monitor", "logs")) if os.path.isdir(p))


def resolve_sources(sources, volumes="/Volumes"):
    if sources:
        return list(sources)
    cards = find_cards(volumes)
    if not cards:
        raise GraphsError("No SD card found: nothing at %s/*/bms-monitor/logs. Mount the card, or pass its "
                          "path, a logs folder or CSV files." % volumes)
    if len(cards) > 1:
        raise GraphsError("Several SD cards found, pass one:\n  " + "\n  ".join(cards))
    return cards


def _card_root(path):
    """The SD card root that contains path (a dir holding bms-monitor/, or the parent of bms-monitor), or None."""
    d = path if os.path.isdir(path) else os.path.dirname(path)
    while True:
        if os.path.basename(d) == "bms-monitor":
            return os.path.dirname(d)
        if os.path.isdir(os.path.join(d, "bms-monitor")):
            return d
        parent = os.path.dirname(d)
        if parent == d:
            return None
        d = parent


def discover(sources, include_unsynced=False):
    csvs, config, roots, unsynced = [], None, [], []
    for src in sources:
        p = os.path.realpath(src)
        if os.path.isfile(p):
            csvs.append(p)
            root = _card_root(p)
        elif os.path.isdir(p):
            root = _card_root(p)
            if os.path.isdir(os.path.join(p, "bms-monitor", "logs")):  # card root
                logs = os.path.join(p, "bms-monitor", "logs")
            elif os.path.basename(p) == "bms-monitor" and os.path.isdir(os.path.join(p, "logs")):
                logs = os.path.join(p, "logs")
            else:  # a logs folder, or any folder of CSV files
                logs = p
            if root is None:
                root = p
            found = sorted(glob.glob(os.path.join(logs, "*.csv")))
            skip = [f for f in found if os.path.basename(f).lower() == "unsynced.csv"]
            unsynced += skip
            if not include_unsynced:
                found = [f for f in found if f not in skip]
            if not found:
                hint = " (only unsynced.csv is there; use --include-unsynced)" if skip else ""
                raise GraphsError("No .csv logs in %s%s" % (logs, hint))
            csvs += found
        else:
            raise GraphsError("Not found: %s" % src)
        if root:
            roots.append(root)
            cfg = os.path.join(root, "bms-monitor", "config.ini")
            if config is None and os.path.isfile(cfg):
                config = cfg
    csvs = list(dict.fromkeys(csvs))
    if not csvs:
        raise GraphsError("No CSV logs given")
    f = Found(csvs, config, list(dict.fromkeys(roots)))
    f.unsynced = unsynced
    return f


def _same(a, b):
    try:
        return os.path.samefile(a, b)
    except OSError:
        return False


def check_output(out, found):
    """Refuse an output on the card. Walks the output's existing ancestors with samefile, so letter case
    (FAT volumes are case-insensitive) and symlinks cannot get around it."""
    o = os.path.realpath(out)
    d = os.path.dirname(o)
    while True:
        if os.path.isdir(d):
            for root in found.card_roots:
                if _same(d, root):
                    raise GraphsError("Refusing to write %s: it is on the SD card (%s). Pick another -o path." % (out, root))
        parent = os.path.dirname(d)
        if parent == d:
            break
        d = parent
    if any(_same(o, c) for c in found.csvs if os.path.exists(o)):
        raise GraphsError("Refusing to overwrite a log file: %s" % out)


# ---- CSV logs ----
def num(s, nd):
    if s is None or s == "":
        return None
    v = float(s)
    return round(v, nd) if math.isfinite(v) else None


ROW_ERRORS = (ValueError, TypeError, AttributeError, KeyError, IndexError)
SERIES = ("t", "ok", "v", "a", "w", "soc", "rah", "fah", "tmax", "tmos", "tamb", "spread", "cells")


def parse_row(r):
    """One CSV row -> (battery name, {series: value}, utc offset in minutes). Raises on a torn row."""
    t = datetime.fromisoformat(r["time"])
    off = t.utcoffset()
    if off is None:  # no tz offset: the time cannot be placed
        raise ValueError("time without offset")
    name, status = r["battery"], r["status"]
    if not name or not status or any(v is None for k, v in r.items() if k is not None):  # missing fields
        raise ValueError("short row")
    ok = status == "ok"
    g = (lambda k, nd: num(r[k], nd)) if ok else (lambda k, nd: None)
    temps = [x for x in (g(k, 0) for k in ("t1_c", "t2_c", "t3_c", "t4_c")) if x is not None]
    n = int(r["cell_count"] or 0) if ok else 0
    rec = {"t": int(t.timestamp()), "ok": 1 if ok else 0, "v": g("voltage_v", 3), "a": g("current_a", 3),
           "w": g("power_w", 2), "soc": g("soc_pct", 0), "rah": g("remaining_ah", 2), "fah": g("full_ah", 2),
           "tmax": max(temps) if temps else None, "tmos": g("t_mos_c", 0), "tamb": g("t_ambient_c", 0),
           "spread": g("cell_spread_mv", 0), "cells": [g("cell%d_v" % i, 3) for i in range(1, n + 1)]}
    return name, rec, int(off.total_seconds() // 60)


def load_csvs(paths):
    """Read the logs. A torn or garbled row is skipped and counted in the result's "skipped"."""
    batteries = {}
    offset_min = None
    skipped = 0
    for p in paths:
        with open(p, newline="", encoding="utf-8-sig", errors="replace") as f:
            text = f.read().replace("\x00", "")  # a power cut during a FAT write can leave NUL bytes
        rows = iter(csv.DictReader(io.StringIO(text, newline="")))
        while True:
            try:
                r = next(rows)
                name, rec, off = parse_row(r)
            except StopIteration:
                break
            except csv.Error:  # safety net: the reader cannot go on in this file
                skipped += 1
                break
            except ROW_ERRORS:
                skipped += 1
                continue
            if offset_min is None:
                offset_min = off
            b = batteries.setdefault(name, dict({"name": name}, **{k: [] for k in SERIES}))
            for k in SERIES:
                b[k].append(rec[k])
    for b in batteries.values():  # files are per day; keep each battery in time order
        order = sorted(range(len(b["t"])), key=lambda i: b["t"][i])
        for k in list(b):
            if isinstance(b[k], list):
                b[k] = [b[k][i] for i in order]
    # dicts keep insertion order: the first battery seen in the log comes first, as on the device
    if not batteries:
        raise GraphsError("No readings in the CSV logs")
    return {"offsetMin": offset_min or 0, "batteries": list(batteries.values()), "skipped": skipped}


def build_html(data, from_config):
    limits_source = "Limits from config.ini" if from_config else "Limits are the device defaults"
    payload = json.dumps(data, separators=(",", ":")).replace("<", "\\u003c")
    return TEMPLATE.replace("__LIMITS_SRC__", limits_source).replace("__DATA__", payload)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Build an HTML page of battery graphs from the SD card's CSV logs.")
    ap.add_argument("sources", nargs="*", metavar="SOURCE", help="SD card root, logs folder or CSV files "
                    "(default: the card at /Volumes/*/bms-monitor/logs)")
    ap.add_argument("--include-unsynced", action="store_true",
                    help="also read logs/unsynced.csv (readings taken before the clock was set; its times are wrong)")
    ap.add_argument("-o", "--output", default=DEFAULT_OUT, help="output page (default: %s)" % DEFAULT_OUT)
    args = ap.parse_args(argv)
    found = discover(resolve_sources(args.sources), args.include_unsynced)
    check_output(args.output, found)
    limits, unit = DEFAULT_LIMITS, "C"
    if found.unsynced and not args.include_unsynced:
        print("note: ignoring unsynced.csv (readings from before the clock was set); "
              "use --include-unsynced to read it", file=sys.stderr)
    if found.config:
        with open(found.config, encoding="utf-8-sig", errors="replace") as f:
            limits, unit = parse_config(f.read())
    try:
        data = load_csvs(found.csvs)
    except (ValueError, KeyError) as e:
        raise GraphsError("Not a BMS Monitor CSV log (%s: %s)" % (type(e).__name__, e))
    skipped = data.pop("skipped")
    data.update(limits=limits, tempUnit=unit)
    html = build_html(data, bool(found.config))
    with open(args.output, "w", encoding="utf-8") as f:
        f.write(html)
    n = sum(len(b["t"]) for b in data["batteries"])
    ts = [t for b in data["batteries"] for t in b["t"]]
    day = lambda t: datetime.fromtimestamp(t, timezone(timedelta(minutes=data["offsetMin"]))).strftime("%Y-%m-%d")
    print("%d files, %d batteries, %d readings, %s to %s -> %s%s" % (
        len(found.csvs), len(data["batteries"]), n, day(min(ts)), day(max(ts)), args.output,
        ", skipped %d bad rows" % skipped if skipped else ""))


TEMPLATE = r"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Battery history - BMS Monitor</title>
<style>
.viz-root {
  color-scheme: light;
  --page: #f9f9f9; --surface-1: #ffffff;
  --text-primary: #191919; --text-secondary: #666666;
  --grid: #e7e7e7; --axis: #c2c2c2; --border: rgba(11,11,11,0.10);
  --series-1: #257de0; --series-2: #f47230; --series-3: #00b894; --series-4: #f2a600;
  --critical: #dc3c3d; --track: #ececec;
}
@media (prefers-color-scheme: dark) {
  :root:where(:not([data-theme="light"])) .viz-root {
    color-scheme: dark;
    --page: #0b0b0b; --surface-1: #191919;
    --text-primary: #efefef; --text-secondary: #9c9c9c;
    --grid: #303030; --axis: #474747; --border: rgba(255,255,255,0.10);
    --series-1: #338ced; --series-2: #e76624; --series-3: #00a888; --series-4: #d28e05;
    --critical: #dc3c3d; --track: #2a2a2a;
  }
}
:root[data-theme="dark"] .viz-root {
  color-scheme: dark;
  --page: #0b0b0b; --surface-1: #191919;
  --text-primary: #efefef; --text-secondary: #9c9c9c;
  --grid: #303030; --axis: #474747; --border: rgba(255,255,255,0.10);
  --series-1: #338ced; --series-2: #e76624; --series-3: #00a888; --series-4: #d28e05;
  --critical: #dc3c3d; --track: #2a2a2a;
}
* { box-sizing: border-box; }
body { margin: 0; }
.viz-root { background: var(--page); color: var(--text-primary); min-height: 100vh;
  font: 14px/1.4 system-ui, -apple-system, "Segoe UI", sans-serif; padding: 24px; }
header h1 { margin: 0; font-size: 22px; font-weight: 600; }
header p { margin: 4px 0 0; color: var(--text-secondary); }
.filters { display: flex; flex-wrap: wrap; gap: 8px 20px; align-items: center; margin: 20px 0 16px; }
.seg { display: inline-flex; border: 1px solid var(--border); border-radius: 8px; overflow: hidden; background: var(--surface-1); }
.seg button { border: 0; background: none; color: var(--text-secondary); padding: 6px 12px; font: inherit; cursor: pointer; }
.seg button[aria-pressed="true"] { color: var(--text-primary); font-weight: 600; background: var(--grid); }
.seg button:hover { color: var(--text-primary); }
.toggle { display: inline-flex; align-items: center; gap: 6px; cursor: pointer; color: var(--text-primary); }
.toggle input { margin: 0; }
.key-line { display: inline-block; width: 14px; height: 2px; border-radius: 1px; vertical-align: middle; }
.filters .label { color: var(--text-secondary); }
.spacer { flex: 1; }
.card { background: var(--surface-1); border: 1px solid var(--border); border-radius: 12px; padding: 16px 16px 12px; }
.kpis { margin-bottom: 16px; }
.kpi-row { display: grid; grid-template-columns: 120px 1fr; gap: 8px 16px; align-items: baseline; margin-top: 12px; }
.kpi-tiles { display: grid; grid-template-columns: repeat(7, minmax(0, 1fr)); gap: 12px 16px; }
.kpi-row .bname { font-weight: 600; display: flex; align-items: center; gap: 8px; }
.kpi .lbl { color: var(--text-secondary); font-size: 12px; }
.kpi .val { font-size: 20px; font-weight: 600; }
.kpi .val small { font-size: 12px; font-weight: 400; color: var(--text-secondary); margin-left: 2px; }
.grid { display: grid; grid-template-columns: 1fr 1fr; gap: 16px; }
@media (max-width: 1100px) { .grid { grid-template-columns: 1fr; } .kpi-row { grid-template-columns: 1fr; } .kpi-tiles { grid-template-columns: repeat(4, minmax(0, 1fr)); } }
.card-head { display: flex; align-items: flex-start; gap: 12px; }
.card-head h2 { margin: 0; font-size: 15px; font-weight: 600; }
.card-head p { margin: 2px 0 0; color: var(--text-secondary); font-size: 12px; }
.legend { display: flex; gap: 12px; color: var(--text-secondary); font-size: 12px; margin-left: auto; white-space: nowrap; padding-top: 2px; }
.legend span { display: inline-flex; align-items: center; gap: 6px; }
.tbtn { border: 1px solid var(--border); background: none; color: var(--text-secondary); border-radius: 6px; padding: 2px 8px; font: 12px system-ui, sans-serif; cursor: pointer; }
.tbtn:hover { color: var(--text-primary); }
.plot { position: relative; margin-top: 8px; }
.plot svg { display: block; width: 100%; overflow: visible; }
.plot svg:focus { outline: 2px solid var(--series-1); outline-offset: 2px; border-radius: 4px; }
svg text { fill: var(--text-secondary); font: 11px system-ui, -apple-system, sans-serif; font-variant-numeric: tabular-nums; }
svg text.end { fill: var(--text-primary); font-weight: 600; }
.tip { position: absolute; pointer-events: none; background: var(--surface-1); border: 1px solid var(--border);
  border-radius: 8px; padding: 8px 10px; box-shadow: 0 4px 16px rgba(0,0,0,0.18); font-size: 12px; min-width: 140px; display: none; z-index: 2; }
.tip .when { color: var(--text-secondary); margin-bottom: 4px; }
.tip .row { display: flex; align-items: center; gap: 8px; white-space: nowrap; }
.tip .row b { font-weight: 600; color: var(--text-primary); font-variant-numeric: tabular-nums; }
.tip .row .nm { color: var(--text-secondary); }
.table-wrap { max-height: 260px; overflow: auto; margin-top: 8px; border-top: 1px solid var(--grid); }
table { border-collapse: collapse; width: 100%; font-size: 12px; font-variant-numeric: tabular-nums; }
th, td { text-align: right; padding: 4px 8px; border-bottom: 1px solid var(--grid); }
th:first-child, td:first-child { text-align: left; }
th { position: sticky; top: 0; background: var(--surface-1); color: var(--text-secondary); font-weight: 600; }
.meters { display: grid; grid-template-columns: 1fr 1fr; gap: 8px 32px; margin-top: 12px; }
.meter-b { font-weight: 600; display: flex; align-items: center; gap: 8px; margin-bottom: 4px; }
.meter { display: grid; grid-template-columns: 52px 1fr 64px; align-items: center; gap: 10px; font-size: 12px; margin: 6px 0; }
.meter .nm { color: var(--text-secondary); }
.meter .bar { position: relative; height: 8px; border-radius: 4px; background: var(--track); }
.meter .bar i { position: absolute; left: 0; top: 0; bottom: 0; border-radius: 4px; }
.meter .v { text-align: right; font-variant-numeric: tabular-nums; }
.meter .v.bad { color: var(--critical); font-weight: 600; }
.meters-foot { color: var(--text-secondary); font-size: 12px; margin-top: 8px; }
.empty { color: var(--text-secondary); padding: 40px 0; text-align: center; }
footer { color: var(--text-secondary); font-size: 12px; margin-top: 20px; }
</style>
</head>
<body>
<div class="viz-root">
<header>
  <h1>Battery history</h1>
  <p id="sub"></p>
</header>
<div class="filters" role="group" aria-label="Filters">
  <span class="label">Range</span>
  <div class="seg" id="range"></div>
  <span class="label">Batteries</span>
  <span id="bats" style="display:inline-flex;gap:16px"></span>
  <span class="spacer"></span>
  <div class="seg" id="theme" aria-label="Theme">
    <button data-t="auto">Auto</button><button data-t="light">Light</button><button data-t="dark">Dark</button>
  </div>
</div>
<section class="card kpis" aria-label="Summary for the selected range">
  <div class="card-head"><div><h2>Summary</h2><p id="kpi-sub"></p></div></div>
  <div id="kpi"></div>
</section>
<div class="grid" id="charts"></div>
<footer id="foot"></footer>
</div>
<script>
"use strict";
const D = __DATA__;
const L = D.limits, TF = D.tempUnit === "F", OFF = D.offsetMin * 60, GAP = 15 * 60, MONTHS = ["Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"];
const COLORS = ["var(--series-1)", "var(--series-2)", "var(--series-3)", "var(--series-4)"];
const NS = "http://www.w3.org/2000/svg";
const pad2 = n => String(n).padStart(2, "0");
const local = t => new Date((t + OFF) * 1000);
const fmtClock = t => { const d = local(t); return pad2(d.getUTCHours()) + ":" + pad2(d.getUTCMinutes()); };
const fmtDay = t => { const d = local(t); return MONTHS[d.getUTCMonth()] + " " + d.getUTCDate(); };
const fmtWhen = t => fmtDay(t) + ", " + fmtClock(t);
const dayKey = t => local(t).toISOString().slice(0, 10);
const tzName = (() => { const h = -D.offsetMin / 60; return "UTC" + (D.offsetMin < 0 ? "−" : "+") + Math.abs(D.offsetMin / 60); })();
const el = (tag, attrs = {}, text) => { const e = document.createElement(tag); for (const k in attrs) e.setAttribute(k, attrs[k]); if (text != null) e.textContent = text; return e; };
const sv = (tag, attrs = {}, text) => { const e = document.createElementNS(NS, tag); for (const k in attrs) e.setAttribute(k, attrs[k]); if (text != null) e.textContent = text; return e; };
const keyLine = c => { const s = el("span", { class: "key-line" }); s.style.background = c; return s; };

const allT = D.batteries.flatMap(b => b.t);
const T0 = Math.min(...allT), T1 = Math.max(...allT);
const state = { from: T0, to: T1, show: D.batteries.map(() => true), rangeId: "all" };

// ---- ranges: all, each logged day, last 6 h ----
function ranges() {
  const out = [{ id: "all", label: "All", from: T0, to: T1 }];
  const days = [...new Set(allT.map(dayKey))].sort();
  for (const k of days) {
    const ts = allT.filter(t => dayKey(t) === k);
    out.push({ id: k, label: fmtDay(ts[0]), from: Math.min(...ts), to: Math.max(...ts) });
  }
  out.push({ id: "6h", label: "Last 6 h", from: T1 - 6 * 3600, to: T1 });
  return out;
}

// ---- numbers ----
function niceStep(span, n) {
  const raw = span / n, p = Math.pow(10, Math.floor(Math.log10(raw)));
  for (const m of [1, 2, 5, 10]) if (m * p >= raw) return m * p;
  return 10 * p;
}
function niceDomain(lo, hi, minSpan, clampLo, clampHi) {
  if (hi - lo < minSpan) { const c = (lo + hi) / 2; lo = c - minSpan / 2; hi = c + minSpan / 2; }
  if (clampHi != null && hi > clampHi) { lo -= hi - clampHi; hi = clampHi; }
  if (clampLo != null && lo < clampLo) { hi += clampLo - lo; lo = clampLo; }
  if (clampHi != null && hi > clampHi) hi = clampHi;
  const step = niceStep(hi - lo, 4);
  lo = Math.floor(lo / step + 1e-9) * step; hi = Math.ceil(hi / step - 1e-9) * step;
  if (clampLo != null) lo = Math.max(lo, clampLo);
  if (clampHi != null) hi = Math.min(hi, clampHi);
  return { lo, hi, step };
}
const decimals = step => Math.max(0, -Math.floor(Math.log10(step) + 1e-9));
const sample = (b, i) => ({ t: b.t[i], ok: b.ok[i] });
function idxRange(b) { const out = []; for (let i = 0; i < b.t.length; i++) if (b.t[i] >= state.from && b.t[i] <= state.to) out.push(i); return out; }

// ---- chart definitions ----
const tu = TF ? "°F" : "°C", tconv = c => c == null ? null : TF ? c * 9 / 5 + 32 : c;
const signed = (v, d) => (v > 0 ? "+" : v < 0 ? "−" : "") + Math.abs(v).toFixed(d);
const CHARTS = [
  { id: "soc", title: "State of charge", unit: "%", get: (b, i) => b.soc[i], fmt: v => v.toFixed(0) + " %",
    sub: () => `Alert below ${L.socLow} %`, domain: (lo, hi) => niceDomain(lo, hi, 10, 0, 100), refs: [{ v: L.socLow, label: "SOC low" }] },
  { id: "cur", title: "Current", unit: "A", get: (b, i) => b.a[i], fmt: v => signed(v, 2) + " A",
    extra: (b, i) => b.w[i] != null ? signed(b.w[i], 1) + " W" : "",
    sub: () => "Above zero: charging. Below zero: discharging.", zero: true,
    domain: (lo, hi) => niceDomain(Math.min(lo, 0), Math.max(hi, 0), 1) },
  { id: "volt", title: "Voltage", unit: "V", get: (b, i) => b.v[i], fmt: v => v.toFixed(2) + " V",
    sub: () => "Pack voltage", domain: (lo, hi) => niceDomain(lo, hi, 0.2) },
  { id: "spread", title: "Cell spread", unit: "mV", get: (b, i) => b.spread[i], fmt: v => v.toFixed(0) + " mV",
    sub: () => `Highest cell minus lowest cell. Alert above ${L.spreadHigh} mV`,
    domain: (lo, hi) => niceDomain(0, Math.max(hi, 20), 20, 0), refs: [{ v: L.spreadHigh, label: "Spread alert" }] },
  { id: "temp", title: "Temperature", unit: tu, get: (b, i) => tconv(b.tmax[i]), fmt: v => v.toFixed(0) + " " + tu,
    sub: () => `Hottest of the four cell sensors. Alert above ${tconv(L.tempHigh).toFixed(0)} ${tu}`,
    domain: (lo, hi) => niceDomain(lo, hi, TF ? 18 : 10), refs: [{ v: tconv(L.tempHigh), label: "Temp alert" }] },
];

// ---- one line chart ----
function lineChart(card, def) {
  const plot = card.querySelector(".plot");
  plot.textContent = "";
  const W = Math.max(320, plot.clientWidth), H = 236, M = { l: 44, r: 58, t: 22, b: 26 };
  const iw = W - M.l - M.r, ih = H - M.t - M.b;
  const series = [];
  D.batteries.forEach((b, bi) => {
    if (!state.show[bi]) return;
    const pts = idxRange(b).filter(i => b.ok[i] && def.get(b, i) != null).map(i => ({ t: b.t[i], v: def.get(b, i), i }));
    series.push({ b, bi, color: COLORS[bi % COLORS.length], pts });
  });
  const vals = series.flatMap(s => s.pts.map(p => p.v));
  if (!vals.length) { plot.append(el("div", { class: "empty" }, "No readings in this range")); return; }
  const dom = def.domain(Math.min(...vals), Math.max(...vals));
  const x = t => M.l + (state.to === state.from ? iw / 2 : (t - state.from) / (state.to - state.from) * iw);
  const y = v => M.t + ih - (v - dom.lo) / (dom.hi - dom.lo) * ih;
  const svg = sv("svg", { viewBox: `0 0 ${W} ${H}`, height: H, tabindex: 0, role: "img",
    "aria-label": `${def.title} over time, ${series.map(s => s.b.name).join(" and ")}. Use the left and right arrow keys to read values.` });
  const g = sv("g"); svg.append(g);
  // grid + y ticks
  const dec = decimals(dom.step);
  for (let k = Math.ceil(dom.lo / dom.step - 1e-9); k * dom.step <= dom.hi + dom.step / 1e6; k++) {
    const v = k * dom.step, yy = Math.round(y(v)) + 0.5;
    g.append(sv("line", { x1: M.l, x2: M.l + iw, y1: yy, y2: yy, stroke: "var(--grid)", "stroke-width": 1 }));
    g.append(sv("text", { x: M.l - 6, y: yy + 4, "text-anchor": "end" }, (Math.abs(v) < 1e-9 ? 0 : v).toFixed(dec).replace("-", "−")));
  }
  g.append(sv("text", { x: M.l - 6, y: 9, "text-anchor": "end" }, def.unit));
  // x ticks
  const span = state.to - state.from;
  const steps = [900, 1800, 3600, 7200, 10800, 21600, 43200, 86400];
  const xs = steps.find(s => span / s <= 7) || 86400;
  const first = Math.ceil((state.from + OFF) / xs) * xs - OFF;
  for (let t = first; t <= state.to; t += xs) {
    const xx = Math.round(x(t)) + 0.5, d = local(t);
    const label = d.getUTCHours() === 0 && d.getUTCMinutes() === 0 ? fmtDay(t) : fmtClock(t);
    g.append(sv("line", { x1: xx, x2: xx, y1: M.t + ih, y2: M.t + ih + 4, stroke: "var(--axis)" }));
    g.append(sv("text", { x: xx, y: M.t + ih + 17, "text-anchor": "middle" }, label));
  }
  // baseline (axis) and the zero line for signed charts
  const baseV = def.zero ? 0 : dom.lo, by = Math.round(y(baseV)) + 0.5;
  g.append(sv("line", { x1: M.l, x2: M.l + iw, y1: by, y2: by, stroke: "var(--axis)", "stroke-width": 1 }));
  if (def.zero) {
    if (dom.hi > 0) g.append(sv("text", { x: M.l + 6, y: y(dom.hi) + 12 }, "▲ charging"));
    if (dom.lo < 0) g.append(sv("text", { x: M.l + 6, y: y(dom.lo) - 6 }, "▼ discharging"));
  }
  // reference lines (only inside the plotted range; the subtitle names the limit either way)
  for (const r of def.refs || []) {
    if (r.v < dom.lo || r.v > dom.hi) continue;
    const ry = y(r.v);
    g.append(sv("line", { x1: M.l, x2: M.l + iw, y1: ry, y2: ry, stroke: "var(--text-secondary)", "stroke-width": 1.5, "stroke-dasharray": "6 4" }));
    g.append(sv("text", { x: M.l + iw, y: ry - 5, "text-anchor": "end" }, `${r.label} ${def.fmt(r.v)}`));
  }
  // lines, broken at gaps longer than 15 min
  for (const s of series) {
    let d = "", prev = null;
    for (const p of s.pts) {
      d += (prev && p.t - prev.t <= GAP ? "L" : "M") + x(p.t).toFixed(1) + "," + y(p.v).toFixed(1);
      prev = p;
    }
    g.append(sv("path", { d, fill: "none", stroke: s.color, "stroke-width": 2, "stroke-linejoin": "round", "stroke-linecap": "round" }));
  }
  // end markers + end values (skipped when they would collide)
  const ends = series.filter(s => s.pts.length).map(s => ({ s, p: s.pts[s.pts.length - 1] }));
  const clash = ends.length > 1 && ends.some((a, i) => ends.some((b, j) => j > i && Math.abs(y(a.p.v) - y(b.p.v)) < 14));
  for (const { s, p } of ends) {
    g.append(sv("circle", { cx: x(p.t), cy: y(p.v), r: 4, fill: s.color, stroke: "var(--surface-1)", "stroke-width": 2 }));
    if (!clash) g.append(sv("text", { class: "end", x: x(p.t) + 8, y: y(p.v) + 4 }, def.fmt(p.v)));
  }
  // crosshair + tooltip
  const times = [...new Set(series.flatMap(s => s.pts.map(p => p.t)))].sort((a, b) => a - b);
  const cross = sv("line", { y1: M.t, y2: M.t + ih, stroke: "var(--text-secondary)", "stroke-width": 1, visibility: "hidden" });
  const dots = series.map(s => { const c = sv("circle", { r: 4, fill: s.color, stroke: "var(--surface-1)", "stroke-width": 2, visibility: "hidden" }); return c; });
  g.append(cross, ...dots);
  const hit = sv("rect", { x: M.l, y: M.t, width: iw, height: ih, fill: "transparent" });
  svg.append(hit);
  const tip = el("div", { class: "tip", role: "status" });
  plot.append(svg, tip);
  let cur = -1;
  function nearestIdx(t) {
    let lo = 0, hi = times.length - 1;
    while (hi - lo > 1) { const m = (lo + hi) >> 1; if (times[m] < t) lo = m; else hi = m; }
    return Math.abs(times[lo] - t) <= Math.abs(times[hi] - t) ? lo : hi;
  }
  function show(k) {
    if (!times.length) return;
    cur = Math.max(0, Math.min(times.length - 1, k));
    const t = times[cur], cx = x(t);
    cross.setAttribute("x1", cx); cross.setAttribute("x2", cx); cross.setAttribute("visibility", "visible");
    tip.textContent = "";
    tip.append(el("div", { class: "when" }, fmtWhen(t)));
    series.forEach((s, si) => {
      let best = null;
      for (const p of s.pts) if (Math.abs(p.t - t) <= 120 && (!best || Math.abs(p.t - t) < Math.abs(best.t - t))) best = p;
      const row = el("div", { class: "row" });
      row.append(keyLine(s.color));
      if (best) {
        dots[si].setAttribute("cx", x(best.t)); dots[si].setAttribute("cy", y(best.v)); dots[si].setAttribute("visibility", "visible");
        row.append(el("b", {}, def.fmt(best.v)));
        const ex = def.extra && def.extra(s.b, best.i);
        if (ex) row.append(el("span", { class: "nm" }, ex));
      } else {
        dots[si].setAttribute("visibility", "hidden");
        row.append(el("b", {}, "no reading"));
      }
      row.append(el("span", { class: "nm" }, s.b.name));
      tip.append(row);
    });
    tip.style.display = "block";
    const tw = tip.offsetWidth, left = cx + 12 + tw > W ? cx - 12 - tw : cx + 12;
    tip.style.left = (left / W * plot.clientWidth) + "px";
    tip.style.top = "8px";
  }
  function hide() { cross.setAttribute("visibility", "hidden"); dots.forEach(d => d.setAttribute("visibility", "hidden")); tip.style.display = "none"; }
  const toT = ev => { const r = svg.getBoundingClientRect(); const px = (ev.clientX - r.left) / r.width * W; return state.from + (px - M.l) / iw * (state.to - state.from); };
  hit.addEventListener("pointermove", ev => show(nearestIdx(toT(ev))));
  hit.addEventListener("pointerleave", hide);
  svg.addEventListener("focus", () => show(cur < 0 ? times.length - 1 : cur));
  svg.addEventListener("blur", hide);
  svg.addEventListener("keydown", ev => {
    if (ev.key === "ArrowLeft") { show(cur - 1); ev.preventDefault(); }
    else if (ev.key === "ArrowRight") { show(cur + 1); ev.preventDefault(); }
    else if (ev.key === "Home") { show(0); ev.preventDefault(); }
    else if (ev.key === "End") { show(times.length - 1); ev.preventDefault(); }
    else if (ev.key === "Escape") hide();
  });
  card._probe = frac => show(nearestIdx(state.from + frac * (state.to - state.from)));
}

// ---- table view (same values as the chart) ----
function tableView(card, def) {
  const wrap = card.querySelector(".table-wrap");
  wrap.textContent = "";
  const shown = D.batteries.map((b, bi) => ({ b, bi })).filter(o => state.show[o.bi]);
  const times = [...new Set(shown.flatMap(o => idxRange(o.b).map(i => o.b.t[i])))].sort((a, b) => a - b);
  const table = el("table"), head = el("tr");
  head.append(el("th", {}, `Time (${tzName})`));
  shown.forEach(o => head.append(el("th", {}, o.b.name)));
  const thead = el("thead"); thead.append(head); table.append(thead);
  const tbody = el("tbody");
  for (const t of times) {
    const tr = el("tr"); tr.append(el("td", {}, fmtWhen(t)));
    for (const o of shown) {
      const i = o.b.t.indexOf(t);
      const v = i >= 0 && o.b.ok[i] ? def.get(o.b, i) : null;
      tr.append(el("td", {}, v == null ? (i >= 0 ? "no reply" : "") : def.fmt(v)));
    }
    tbody.append(tr);
  }
  table.append(tbody); wrap.append(table);
}

// ---- cells now (meter list, scale = the cell alert limits) ----
function cellsCard(card) {
  const body = card.querySelector(".meters"); body.textContent = "";
  let latestT = null;
  D.batteries.forEach((b, bi) => {
    if (!state.show[bi]) return;
    const idx = idxRange(b).filter(i => b.ok[i] && b.cells[i].length);
    const col = el("div");
    const head = el("div", { class: "meter-b" }); head.append(keyLine(COLORS[bi % COLORS.length]), document.createTextNode(b.name));
    col.append(head);
    if (!idx.length) { col.append(el("div", { class: "empty" }, "No readings")); body.append(col); return; }
    const i = idx[idx.length - 1]; latestT = Math.max(latestT ?? 0, b.t[i]);
    b.cells[i].forEach((v, k) => {
      const row = el("div", { class: "meter" });
      row.append(el("span", { class: "nm" }, "Cell " + (k + 1)));
      const bar = el("div", { class: "bar" }), fill = el("i");
      const bad = v < L.cellLow || v > L.cellHigh;
      const f = Math.max(0, Math.min(1, (v - L.cellLow) / (L.cellHigh - L.cellLow)));
      fill.style.width = (f * 100).toFixed(1) + "%"; fill.style.background = bad ? "var(--critical)" : COLORS[bi % COLORS.length];
      bar.append(fill); row.append(bar);
      row.append(el("span", { class: "v" + (bad ? " bad" : "") }, (bad ? "! " : "") + v.toFixed(3) + " V"));
      col.append(row);
    });
    col.append(el("div", { class: "meters-foot" }, `Spread ${b.spread[i]} mV · ${fmtWhen(b.t[i])}`));
    body.append(col);
  });
  card.querySelector(".card-head p").textContent =
    `Latest reading in the range. Bars run from the low alert (${L.cellLow.toFixed(2)} V) to the high alert (${L.cellHigh.toFixed(2)} V).`;
}

// ---- summary tiles ----
function kpis() {
  const grid = document.getElementById("kpi"); grid.textContent = "";
  const labels = ["Charge now", "Lowest charge", "Energy out", "Energy in", "Peak discharge", "Time discharging", "Cell spread now"];
  D.batteries.forEach((b, bi) => {
    if (!state.show[bi]) return;
    const idx = idxRange(b).filter(i => b.ok[i]);
    const row = el("div", { class: "kpi-row" }), tiles = el("div", { class: "kpi-tiles" });
    const name = el("div", { class: "bname" }); name.append(keyLine(COLORS[bi % COLORS.length]), document.createTextNode(b.name));
    row.append(name, tiles); grid.append(row);
    let eOut = 0, eIn = 0, tDis = 0, peak = 0, minSoc = Infinity;
    idx.forEach((i, k) => {
      peak = Math.max(peak, -b.a[i]); minSoc = Math.min(minSoc, b.soc[i]);
      if (!k) return;
      const j = idx[k - 1], dt = b.t[i] - b.t[j];
      if (dt > GAP) return;
      const w = (b.w[i] + b.w[j]) / 2, a = (b.a[i] + b.a[j]) / 2;
      if (w < 0) eOut += -w * dt / 3600; else eIn += w * dt / 3600;
      if (a <= -0.10) tDis += dt;
    });
    const last = idx[idx.length - 1];
    const hm = s => s >= 3600 ? Math.floor(s / 3600) + " h " + pad2(Math.round(s % 3600 / 60)) + " m" : Math.round(s / 60) + " min";
    const vals = idx.length ? [
      [b.soc[last], "%"], [minSoc, "%"], [eOut.toFixed(1), "Wh"], [eIn.toFixed(1), "Wh"],
      [peak > 0 ? peak.toFixed(2) : "0", "A"], [hm(tDis), ""], [b.spread[last], "mV"]] : labels.map(() => ["–", ""]);
    labels.forEach((lbl, k) => {
      const t = el("div", { class: "kpi" });
      t.append(el("div", { class: "lbl" }, lbl));
      const v = el("div", { class: "val" }, String(vals[k][0]));
      if (vals[k][1]) v.append(el("small", {}, vals[k][1]));
      t.append(v); tiles.append(t);
    });
  });
  document.getElementById("kpi-sub").textContent =
    `${fmtWhen(state.from)} – ${fmtWhen(state.to)}. Energy is summed between readings; gaps over 15 min are skipped.`;
}

// ---- page ----
const cards = [];
function makeCard(def) {
  const card = el("section", { class: "card", "aria-label": def.title });
  const head = el("div", { class: "card-head" });
  const txt = el("div"); txt.append(el("h2", {}, def.title), el("p", {}, def.sub ? def.sub() : ""));
  const legend = el("div", { class: "legend" });
  const btn = el("button", { class: "tbtn", type: "button", "aria-pressed": "false" }, "Table");
  head.append(txt, legend, btn);
  card.append(head);
  if (def.cells) card.append(el("div", { class: "meters" }));
  else card.append(el("div", { class: "plot" }), Object.assign(el("div", { class: "table-wrap" }), { hidden: true }));
  if (def.cells) btn.remove();
  btn.addEventListener("click", () => {
    const on = btn.getAttribute("aria-pressed") !== "true";
    btn.setAttribute("aria-pressed", on); btn.textContent = on ? "Chart" : "Table";
    card.querySelector(".plot").hidden = on; card.querySelector(".table-wrap").hidden = !on;
    if (on) tableView(card, def);
  });
  document.getElementById("charts").append(card);
  cards.push({ card, def, legend });
}
function legends() {
  for (const { def, legend } of cards) {
    legend.textContent = "";
    if (def.cells) continue;
    D.batteries.forEach((b, bi) => { if (state.show[bi]) { const s = el("span"); s.append(keyLine(COLORS[bi % COLORS.length]), document.createTextNode(b.name)); legend.append(s); } });
  }
}
function renderAll() {
  document.getElementById("sub").textContent =
    `${D.batteries.map(b => b.name).join(" and ")} · from the Core2's CSV logs · ${fmtWhen(T0)} – ${fmtWhen(T1)} (${tzName}) · one reading per battery every few minutes`;
  kpis(); legends();
  for (const { card, def } of cards) {
    if (def.cells) { cellsCard(card); continue; }
    lineChart(card, def);
    if (!card.querySelector(".table-wrap").hidden) tableView(card, def);
  }
}
function setup() {
  const rs = ranges(), seg = document.getElementById("range");
  for (const r of rs) {
    const b = el("button", { type: "button", "aria-pressed": r.id === state.rangeId }, r.label);
    b.addEventListener("click", () => {
      state.from = r.from; state.to = r.to; state.rangeId = r.id;
      seg.querySelectorAll("button").forEach(x => x.setAttribute("aria-pressed", x === b)); renderAll();
    });
    seg.append(b);
  }
  const bats = document.getElementById("bats");
  D.batteries.forEach((b, bi) => {
    const lab = el("label", { class: "toggle" }), cb = el("input", { type: "checkbox" });
    cb.checked = true;
    cb.addEventListener("change", () => { state.show[bi] = cb.checked; renderAll(); });
    lab.append(cb, keyLine(COLORS[bi % COLORS.length]), document.createTextNode(b.name));
    bats.append(lab);
  });
  const theme = document.getElementById("theme");
  const setTheme = t => {
    if (t === "auto") document.documentElement.removeAttribute("data-theme"); else document.documentElement.setAttribute("data-theme", t);
    theme.querySelectorAll("button").forEach(x => x.setAttribute("aria-pressed", x.dataset.t === t));
  };
  theme.querySelectorAll("button").forEach(x => x.addEventListener("click", () => setTheme(x.dataset.t)));
  CHARTS.forEach(makeCard);
  makeCard({ id: "cells", title: "Cells now", cells: true });
  const q = new URLSearchParams(location.search);
  setTheme(q.get("theme") || "auto");
  const pick = rs.find(r => r.id === q.get("range")); if (pick) { state.from = pick.from; state.to = pick.to; state.rangeId = pick.id; seg.querySelectorAll("button").forEach((x, k) => x.setAttribute("aria-pressed", rs[k] === pick)); }
  renderAll();
  const tbl = q.get("table");     // e.g. ?table=cur opens that chart's table view, for screenshots
  if (tbl) { const c = cards.find(c => c.def.id === tbl); if (c) c.card.querySelector(".tbtn")?.click(); }
  const probe = q.get("hover");   // e.g. ?hover=cur:0.6 shows the crosshair, for screenshots
  if (probe) { const [id, f] = probe.split(":"); const c = cards.find(c => c.def.id === id); if (c && c.card._probe) c.card._probe(parseFloat(f)); }
  document.getElementById("foot").textContent =
    `__LIMITS_SRC__ (SOC low ${L.socLow} %, cells ${L.cellLow.toFixed(2)}–${L.cellHigh.toFixed(2)} V, spread ${L.spreadHigh} mV, temperature ${tconv(L.tempHigh).toFixed(0)} ${tu}). Lines break where no reading was logged for over 15 min.`;
  let rt; addEventListener("resize", () => { clearTimeout(rt); rt = setTimeout(renderAll, 120); });
}
setup();
</script>
</body>
</html>
"""

def cli():
    try:
        main()
    except (GraphsError, OSError) as e:
        sys.exit("graphs.py: %s" % e)


if __name__ == "__main__":
    cli()
