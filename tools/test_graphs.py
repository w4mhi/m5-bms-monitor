import json, os, re, sys, tempfile, unittest
sys.path.insert(0, os.path.dirname(__file__))
import graphs

HEADER = ("time,battery,mac,status,voltage_v,current_a,power_w,soc_pct,soh_pct,remaining_ah,full_ah,cycles,"
          "t1_c,t2_c,t3_c,t4_c,t_ambient_c,t_mos_c,cell_count,cell_min_v,cell_max_v,cell_spread_mv,"
          + ",".join("cell%d_v" % i for i in range(1, 17)))


def ok_row(time, name, soc=80, temps=(20, 22, 21, 19), cells=(3.3, 3.31, 3.32, 3.29)):
    f = [time, name, "aa:bb", "ok", "13.20", "-1.500", "-19.80", str(soc), "100", "40.0", "50.0", "12"]
    f += [str(t) for t in temps] + ["18", "25", str(len(cells)), "%.3f" % min(cells), "%.3f" % max(cells),
                                    str(round((max(cells) - min(cells)) * 1000))]
    f += ["%.3f" % c for c in cells] + [""] * (16 - len(cells))
    return ",".join(f)


def bad_row(time, name, status="timeout"):
    return ",".join([time, name, "aa:bb", status] + [""] * (len(HEADER.split(",")) - 4))


def write(path, lines):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", newline="") as f:
        f.write(HEADER + "\n" + "\n".join(lines) + "\n")


def read(path):
    with open(path) as f:
        return f.read()


class Base(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.tmp = os.path.realpath(self._tmp.name)

    def card(self, name="CARD"):
        root = os.path.join(self.tmp, name)
        logs = os.path.join(root, "bms-monitor", "logs")
        write(os.path.join(logs, "2026-12-18.csv"), [
            ok_row("2026-12-18T10:00:00-08:00", "Beta"),
            ok_row("2026-12-18T09:00:00-08:00", "Alpha"),
        ])
        write(os.path.join(logs, "2026-12-17.csv"), [
            ok_row("2026-12-17T23:55:00-08:00", "Alpha"),
            bad_row("2026-12-17T23:50:00-08:00", "Beta"),
        ])
        return root


class ParseCsv(Base):
    def test_ok_and_non_ok_rows(self):
        p = os.path.join(self.tmp, "a.csv")
        write(p, [ok_row("2026-12-18T09:00:00-08:00", "Alpha", soc=77),
                  bad_row("2026-12-18T09:05:00-08:00", "Alpha")])
        d = graphs.load_csvs([p])
        b = d["batteries"][0]
        self.assertEqual(b["soc"], [77, None])
        self.assertEqual(b["ok"], [1, 0])
        self.assertEqual(b["tmax"], [22, None])
        self.assertEqual(b["cells"][0], [3.3, 3.31, 3.32, 3.29])
        self.assertEqual(b["cells"][1], [])
        self.assertEqual(d["offsetMin"], -480)

    def test_first_seen_battery_order_and_time_sort_across_files(self):
        root = self.card()
        files = sorted(os.listdir(os.path.join(root, "bms-monitor", "logs")), reverse=True)  # newest file first
        paths = [os.path.join(root, "bms-monitor", "logs", f) for f in files]
        d = graphs.load_csvs(paths)
        self.assertEqual([b["name"] for b in d["batteries"]], ["Beta", "Alpha"])  # Beta is seen first
        for b in d["batteries"]:
            self.assertEqual(b["t"], sorted(b["t"]))
        alpha = d["batteries"][1]
        self.assertEqual(len(alpha["t"]), 2)
        self.assertEqual(alpha["ok"], [1, 1])

    def test_no_rows_is_an_error(self):
        p = os.path.join(self.tmp, "e.csv")
        write(p, [])
        with self.assertRaises(graphs.GraphsError):
            graphs.load_csvs([p])


class Config(Base):
    def test_defaults_without_config(self):
        lim, unit = graphs.parse_config(None)
        self.assertEqual(lim, {"socLow": 20, "cellLow": 3.0, "cellHigh": 3.65, "spreadHigh": 100, "tempHigh": 50})
        self.assertEqual(unit, "C")

    def test_values_quotes_and_comments(self):
        text = ("; comment\n# another\n[general]\nwifi_pass = secret\n[Alerts]\n"
                "soc_low_pct = 30 ; inline\ncell_low_v = \"3.10\"\ncell_high_v=3.60\n"
                "cell_spread_mv = \"80\" ; c\n; temp_high_c = 1\ntemp_high_c = 45\n[display]\ntemp_unit = \"F\"\n")
        lim, unit = graphs.parse_config(text)
        self.assertEqual(lim, {"socLow": 30, "cellLow": 3.1, "cellHigh": 3.6, "spreadHigh": 80, "tempHigh": 45})
        self.assertEqual(unit, "F")

    def test_garbage_falls_back(self):
        text = "[alerts]\nsoc_low_pct = lots\ncell_low_v = nan\ncell_high_v =\ncell_spread_mv = 1e3\ntemp_high_c = hot\n[display]\ntemp_unit = K\n"
        lim, unit = graphs.parse_config(text)
        self.assertEqual(lim, graphs.parse_config(None)[0])
        self.assertEqual(unit, "C")

    def test_bom_and_lowercase_f(self):
        _, unit = graphs.parse_config("﻿[display]\nTEMP_UNIT = f\n")
        self.assertEqual(unit, "F")

    def test_clamps_like_the_device(self):
        lim, _ = graphs.parse_config("[alerts]\nsoc_low_pct = 500\ncell_spread_mv = 1\ntemp_high_c = -5\n")
        self.assertEqual((lim["socLow"], lim["spreadHigh"], lim["tempHigh"]), (100, 5, 0))

    def test_low_not_below_high_resets_both(self):
        lim, _ = graphs.parse_config("[alerts]\ncell_low_v = 3.5\ncell_high_v = 3.4\n")
        self.assertEqual((lim["cellLow"], lim["cellHigh"]), (3.0, 3.65))


class Discovery(Base):
    def test_card_root(self):
        root = self.card()
        r = graphs.discover([root])
        self.assertEqual(len(r.csvs), 2)
        self.assertEqual(r.card_roots, [root])
        self.assertIsNone(r.config)  # no config.ini on this card

    def test_card_root_with_config(self):
        root = self.card()
        cfg = os.path.join(root, "bms-monitor", "config.ini")
        with open(cfg, "w") as f:
            f.write("[display]\ntemp_unit = F\n")
        self.assertEqual(graphs.discover([root]).config, cfg)

    def test_logs_folder_picks_up_config_next_to_it(self):
        root = self.card()
        cfg = os.path.join(root, "bms-monitor", "config.ini")
        with open(cfg, "w") as f:
            f.write("[display]\ntemp_unit = F\n")
        r = graphs.discover([os.path.join(root, "bms-monitor", "logs")])
        self.assertEqual(len(r.csvs), 2)
        self.assertEqual(r.config, cfg)
        self.assertEqual(r.card_roots, [root])

    def test_plain_csv_files(self):
        p = os.path.join(self.tmp, "x", "one.csv")
        write(p, [ok_row("2026-12-18T09:00:00-08:00", "A")])
        r = graphs.discover([p])
        self.assertEqual(r.csvs, [p])
        self.assertIsNone(r.config)

    def test_no_csv_is_an_error(self):
        os.makedirs(os.path.join(self.tmp, "empty", "bms-monitor", "logs"))
        with self.assertRaises(graphs.GraphsError):
            graphs.discover([os.path.join(self.tmp, "empty")])

    def test_missing_path_is_an_error(self):
        with self.assertRaises(graphs.GraphsError):
            graphs.discover([os.path.join(self.tmp, "nope")])

    def test_auto_detect_one_card(self):
        vol = os.path.join(self.tmp, "Volumes")
        self.card_in(vol, "SD")
        os.makedirs(os.path.join(vol, "Macintosh HD"))
        self.assertEqual(graphs.find_cards(vol), [os.path.join(vol, "SD")])

    def card_in(self, vol, name):
        logs = os.path.join(vol, name, "bms-monitor", "logs")
        write(os.path.join(logs, "2026-12-18.csv"), [ok_row("2026-12-18T09:00:00-08:00", "A")])

    def test_auto_detect_none_and_several(self):
        vol = os.path.join(self.tmp, "Volumes")
        os.makedirs(vol)
        with self.assertRaises(graphs.GraphsError) as c:
            graphs.resolve_sources([], vol)
        self.assertIn("No SD card", str(c.exception))
        self.card_in(vol, "SD1")
        self.card_in(vol, "SD2")
        with self.assertRaises(graphs.GraphsError) as c:
            graphs.resolve_sources([], vol)
        self.assertIn("SD1", str(c.exception))
        self.assertIn("SD2", str(c.exception))


class Output(Base):
    def run_main(self, args):
        import contextlib, io
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            graphs.main(args)
        return out.getvalue()

    def embedded(self, html):
        m = re.search(r"const D = (.*?);\nconst L = ", html, re.S)
        return json.loads(m.group(1))

    def test_html_has_no_passwords_and_reads_only_the_alert_keys(self):
        root = self.card()
        with open(os.path.join(root, "bms-monitor", "config.ini"), "w") as f:
            f.write("[wifi]\nssid = MyNetSsid\npassword = hunter2-wifi\n[mqtt]\npassword = \"hunter2-mqtt\"\n"
                    "[alerts]\ntemp_high_c = 44\n")
        out = os.path.join(self.tmp, "o.html")
        text = self.run_main([root, "-o", out])
        html = read(out)
        for s in ("hunter2", "MyNetSsid"):
            self.assertNotIn(s, html)
            self.assertNotIn(s, text)
        d = self.embedded(html)
        self.assertEqual(d["limits"]["tempHigh"], 44)
        self.assertIn("Limits from config.ini", html)
        self.assertEqual(set(d), {"offsetMin", "limits", "tempUnit", "batteries"})

    def test_footer_without_config_and_unit_f(self):
        root = self.card()
        out = os.path.join(self.tmp, "o.html")
        self.run_main([root, "-o", out])
        html = read(out)
        self.assertIn("device defaults", html)
        self.assertEqual(self.embedded(html)["tempUnit"], "C")
        with open(os.path.join(root, "bms-monitor", "config.ini"), "w") as f:
            f.write("[display]\ntemp_unit = F\n")
        self.run_main([root, "-o", out])
        html = read(out)
        self.assertEqual(self.embedded(html)["tempUnit"], "F")
        self.assertIn("Limits from config.ini", html)

    def test_slash_in_data_is_escaped(self):
        p = os.path.join(self.tmp, "a.csv")
        write(p, [ok_row("2026-12-18T09:00:00-08:00", "</script><b>")])
        out = os.path.join(self.tmp, "o.html")
        self.run_main([p, "-o", out])
        html = read(out)
        self.assertNotIn("</script><b>", html)
        self.assertEqual(self.embedded(html)["batteries"][0]["name"], "</script><b>")

    def test_refuses_output_on_the_card(self):
        root = self.card()
        for out in (os.path.join(root, "graphs.html"), os.path.join(root, "bms-monitor", "logs", "g.html")):
            with self.assertRaises(graphs.GraphsError):
                self.run_main([root, "-o", out])
            self.assertFalse(os.path.exists(out))
        # also when the source was given as the logs folder
        out = os.path.join(root, "x.html")
        with self.assertRaises(graphs.GraphsError):
            self.run_main([os.path.join(root, "bms-monitor", "logs"), "-o", out])

    def test_default_output_name_and_summary_line(self):
        root = self.card()
        cwd = os.getcwd()
        os.chdir(self.tmp)
        try:
            text = self.run_main([root])
        finally:
            os.chdir(cwd)
        self.assertTrue(os.path.exists(os.path.join(self.tmp, "bms-graphs.html")))
        self.assertEqual(len(text.strip().splitlines()), 1)
        for s in ("2 files", "2 batteries", "4 readings", "2026-12-17", "2026-12-18", "bms-graphs.html"):
            self.assertIn(s, text)


class Robustness(Base):
    def out(self, p):
        o = os.path.join(self.tmp, "o.html")
        import contextlib, io
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            graphs.main([p, "-o", o])
        return buf.getvalue(), read(o)

    def test_torn_short_and_offsetless_rows_are_skipped_and_counted(self):
        p = os.path.join(self.tmp, "t.csv")
        write(p, [ok_row("2026-12-17T18:00:00-08:00", "A"),
                  "2026-12-17T18:2",
                  "2026-12-17T18:05:00-08:00,A,aa:bb,ok,13.2",
                  ok_row("2026-12-17T18:06:00", "A"),
                  ok_row("2026-12-17T18:15:00-08:00", "A")])
        d = graphs.load_csvs([p])
        self.assertEqual(len(d["batteries"][0]["t"]), 2)
        self.assertEqual(d["skipped"], 3)
        for k, v in d["batteries"][0].items():
            if isinstance(v, list):
                self.assertEqual(len(v), len(d["batteries"][0]["t"]), k)  # no half-appended rows
        text, _ = self.out(p)
        self.assertIn("skipped %d bad rows" % d["skipped"], text)

    def test_clean_file_has_no_skip_note(self):
        p = os.path.join(self.tmp, "t.csv")
        write(p, [ok_row("2026-12-17T18:00:00-08:00", "A")])
        text, _ = self.out(p)
        self.assertNotIn("skipped", text)

    def test_bom_and_utf8_name(self):
        p = os.path.join(self.tmp, "b.csv")
        with open(p, "w", encoding="utf-8-sig", newline="") as f:
            f.write(HEADER + "\n" + ok_row("2026-12-18T09:00:00-08:00", "Batterie \u00e9\u00e8") + "\n")
        d = graphs.load_csvs([p])
        self.assertEqual(d["batteries"][0]["name"], "Batterie \u00e9\u00e8")
        self.assertEqual(d["skipped"], 0)

    def test_invalid_utf8_does_not_crash(self):
        p = os.path.join(self.tmp, "b.csv")
        with open(p, "wb") as f:
            f.write((HEADER + "\n" + ok_row("2026-12-18T09:00:00-08:00", "A\xffB") + "\n").encode("latin-1"))
        self.assertEqual(len(graphs.load_csvs([p])["batteries"][0]["t"]), 1)

    def test_every_lt_is_escaped(self):
        p = os.path.join(self.tmp, "a.csv")
        write(p, [ok_row("2026-12-18T09:00:00-08:00", "<!--<script>")])
        _, html = self.out(p)
        m = re.search(r"const D = (.*?);\nconst L = ", html, re.S)
        self.assertNotIn("<", m.group(1))
        self.assertEqual(json.loads(m.group(1))["batteries"][0]["name"], "<!--<script>")

    def test_nan_and_inf_become_none(self):
        self.assertIsNone(graphs.num("nan", 2))
        self.assertIsNone(graphs.num("inf", 2))
        self.assertIsNone(graphs.num("-inf", 2))
        self.assertEqual(graphs.num("1.234", 2), 1.23)

    def test_unsynced_skipped_by_default(self):
        root = self.card()
        logs = os.path.join(root, "bms-monitor", "logs")
        write(os.path.join(logs, "unsynced.csv"), [ok_row("1970-01-01T00:00:10+00:00", "Alpha")])
        r = graphs.discover([root])
        self.assertEqual(len(r.csvs), 2)
        self.assertTrue(r.unsynced)
        r = graphs.discover([root], include_unsynced=True)
        self.assertEqual(len(r.csvs), 3)

    def test_unsynced_cli_note_and_flag(self):
        root = self.card()
        logs = os.path.join(root, "bms-monitor", "logs")
        write(os.path.join(logs, "unsynced.csv"), [ok_row("1970-01-01T00:00:10+00:00", "Alpha")])
        import contextlib, io
        o = os.path.join(self.tmp, "o.html")
        err = io.StringIO()
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(err):
            graphs.main([root, "-o", o])
        self.assertIn("unsynced.csv", err.getvalue())
        self.assertIn("--include-unsynced", err.getvalue())
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            graphs.main([root, "-o", o, "--include-unsynced"])
        self.assertIn("3 files", out.getvalue())


class CardGuard(Base):
    def cfg(self, root, text="[display]\ntemp_unit = F\n"):
        cfg = os.path.join(root, "bms-monitor", "config.ini")
        with open(cfg, "w") as f:
            f.write(text)
        return cfg

    def test_file_source_on_a_card_finds_root_and_config(self):
        root = self.card()
        cfg = self.cfg(root)
        csv_ = os.path.join(root, "bms-monitor", "logs", "2026-12-18.csv")
        r = graphs.discover([csv_])
        self.assertEqual(r.card_roots, [root])
        self.assertEqual(r.config, cfg)
        with self.assertRaises(graphs.GraphsError):
            graphs.check_output(os.path.join(root, "o.html"), r)

    def test_bms_monitor_folder_as_source(self):
        root = self.card()
        cfg = self.cfg(root)
        r = graphs.discover([os.path.join(root, "bms-monitor")])
        self.assertEqual(len(r.csvs), 2)
        self.assertEqual(r.card_roots, [root])
        self.assertEqual(r.config, cfg)

    def test_output_with_other_letter_case_is_refused(self):
        root = self.card("Card")
        swapped = os.path.join(self.tmp, "cARD")
        if not os.path.exists(swapped):
            self.skipTest("case-sensitive filesystem")
        r = graphs.discover([root])
        with self.assertRaises(graphs.GraphsError):
            graphs.check_output(os.path.join(swapped, "BMS-Monitor", "x.html"), r)
        with self.assertRaises(graphs.GraphsError):
            graphs.check_output(os.path.join(swapped, "x.html"), r)

    def test_output_beside_the_card_is_allowed(self):
        root = self.card()
        graphs.check_output(os.path.join(self.tmp, "o.html"), graphs.discover([root]))
        graphs.check_output(os.path.join(self.tmp, "CARD2", "o.html"), graphs.discover([root]))

    def test_config_quoted_semicolon_and_unclosed_section(self):
        lim, _ = graphs.parse_config('[alerts]\nsoc_low_pct = "30 ; 5"\n')
        self.assertEqual(lim["socLow"], 20)  # the quoted ';' is part of the value, so it is not an int
        lim, _ = graphs.parse_config("[alerts\nsoc_low_pct = 30\n")
        self.assertEqual(lim["socLow"], 30)

    def test_config_splits_on_newline_only(self):
        lim, unit = graphs.parse_config("[alerts]\r\nsoc_low_pct = 33\r\n[display]\r\ntemp_unit = F\r\n")
        self.assertEqual((lim["socLow"], unit), (33, "F"))
        lim, _ = graphs.parse_config("[alerts]\rsoc_low_pct = 33\r")  # a lone CR is not a line break (Ini.cpp)
        self.assertEqual(lim["socLow"], 20)


class Nul(Base):
    def raw(self, name, lines):
        p = os.path.join(self.tmp, name)
        with open(p, "wb") as f:
            f.write("\n".join(lines).encode("utf-8") + b"\n")
        return p

    def test_nul_at_start_of_file(self):
        p = self.raw("n.csv", ["\x00\x00" + HEADER, ok_row("2026-12-18T09:00:00-08:00", "A"),
                               ok_row("2026-12-18T09:05:00-08:00", "A")])
        d = graphs.load_csvs([p])  # the damaged header is dropped of NULs, so rows still load
        self.assertEqual(len(d["batteries"][0]["t"]), 2)

    def test_nul_inside_a_row_keeps_the_others(self):
        p = self.raw("n.csv", [HEADER, ok_row("2026-12-18T09:00:00-08:00", "A"),
                               "2026-12-18T09:0\x00\x00\x00", ok_row("2026-12-18T09:10:00-08:00", "A")])
        d = graphs.load_csvs([p])
        self.assertEqual(len(d["batteries"][0]["t"]), 2)
        self.assertEqual(d["skipped"], 1)

    def test_csv_error_is_counted_not_raised(self):
        import unittest.mock as m
        p = self.raw("n.csv", [HEADER, ok_row("2026-12-18T09:00:00-08:00", "A")])
        real = graphs.csv.DictReader

        def boom(f):
            yield from real(f)
            raise graphs.csv.Error("boom")
        with m.patch.object(graphs.csv, "DictReader", boom):
            d = graphs.load_csvs([p])
        self.assertEqual(len(d["batteries"][0]["t"]), 1)
        self.assertEqual(d["skipped"], 1)

    def test_unsynced_only_message_mentions_the_flag(self):
        root = os.path.join(self.tmp, "C")
        write(os.path.join(root, "bms-monitor", "logs", "unsynced.csv"), [ok_row("1970-01-01T00:00:10+00:00", "A")])
        with self.assertRaises(graphs.GraphsError) as c:
            graphs.discover([root])
        self.assertIn("--include-unsynced", str(c.exception))


if __name__ == "__main__":
    unittest.main()
