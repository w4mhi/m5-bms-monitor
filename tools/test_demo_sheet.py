"""Checks tools/demo_sheet.py without a device: the capture order (plan), the shot lists and the argument checks.

    python tools/test_demo_sheet.py
"""
import contextlib, io, os, re, sys, unittest
sys.path.insert(0, os.path.dirname(__file__))
import demo_sheet

SHEET = [name for name, _, _ in demo_sheet.SHOTS]
EXTRA = [name for name, _, _ in demo_sheet.MENU_SHOTS]
COMMANDS = {name: cmds for name, cmds, _ in demo_sheet.SHOTS + demo_sheet.MENU_SHOTS}


class PlanTest(unittest.TestCase):
    def test_each_theme_in_turn(self):
        steps = demo_sheet.plan(["settings0", "demo1", "empty"], ["hud", "neon"])
        self.assertEqual(steps, [("hud", "empty"), ("hud", "demo1"), ("hud", "settings0"),
                                 ("neon", "empty"), ("neon", "demo1"), ("neon", "settings0")])

    def test_order_follows_the_shot_lists_not_the_arguments(self):
        steps = demo_sheet.plan(["splash", "cells", "pulse2", "empty", "demo2"], [None])
        self.assertEqual([name for _, name in steps], ["empty", "demo2", "cells", "pulse2", "splash"])
        self.assertTrue(all(theme is None for theme, _ in steps))

    def test_sheet_shots_then_extras_with_splash_last(self):
        steps = demo_sheet.plan(list(reversed(SHEET + EXTRA)), ["classic"])
        self.assertEqual([name for _, name in steps], SHEET + EXTRA)
        self.assertEqual(steps[-1], ("classic", "splash"))  # its 15 s hold must not hold up other shots

    def test_only_the_named_shots(self):
        self.assertEqual(demo_sheet.plan(["demo1"], ["hud", "neon"]), [("hud", "demo1"), ("neon", "demo1")])


class ShotsTest(unittest.TestCase):
    def test_nine_sheet_shots_empty_first(self):
        self.assertEqual(len(SHEET), 9)
        self.assertEqual(SHEET[0], "empty")
        self.assertEqual(COMMANDS["empty"], ["demo 0"])
        self.assertNotIn("live", SHEET + EXTRA)  # the sheet never shows the real batteries
        self.assertEqual(len(set(SHEET + EXTRA)), len(SHEET + EXTRA))

    def test_demo_shots_start_with_demo_n(self):
        # `demo N` resets the view and any held pulse, so a shot does not depend on the one before it.
        for name in SHEET + EXTRA:
            if name != "splash":
                self.assertRegex(COMMANDS[name][0], r"^demo [0-4]$", name)

    def test_pulse2_holds_another_level_than_demo1(self):
        self.assertEqual(COMMANDS["demo1"], ["demo 1"])  # `shot` draws the pulse at its resting level
        self.assertEqual(COMMANDS["pulse2"][0], "demo 1")
        held = [c for c in COMMANDS["pulse2"] if c.startswith("demo pulse ")]
        self.assertEqual(len(held), 1)
        self.assertTrue(0 <= int(held[0].split()[2]) <= 255)

    def test_no_shot_shows_the_setup_banner(self):
        # A setup-banner screenshot is never committed, the placeholder one included: keep it out of the sheet tool.
        for name, cmds in COMMANDS.items():
            self.assertFalse(any(re.search(r"banner|portal", c) for c in cmds), name)


class ArgsTest(unittest.TestCase):
    def parse(self, *argv):
        return demo_sheet.parse_args(list(argv))

    def error(self, *argv):
        err = io.StringIO()
        with contextlib.redirect_stderr(err), self.assertRaises(SystemExit) as cm:
            demo_sheet.parse_args(list(argv))
        self.assertEqual(cm.exception.code, 2)
        return err.getvalue()

    def test_one_theme(self):
        a = self.parse("PORT", "out.png", "--theme", "neon")
        self.assertEqual(a.themes, ["neon"])
        self.assertEqual(a.names, SHEET)
        self.assertIn("NEON", a.title)

    def test_no_theme(self):
        self.assertEqual(self.parse("PORT", "out.png").themes, [])

    def test_theme_list_is_trimmed(self):
        a = self.parse("PORT", "--theme", " hud, neon ,classic", "--screens", "shots")
        self.assertEqual(a.themes, ["hud", "neon", "classic"])

    def test_unknown_theme(self):
        msg = self.error("PORT", "--only", "demo1", "--theme", "hud,blue")
        self.assertIn("unknown theme", msg)
        self.assertIn("blue", msg)

    def test_empty_theme_list(self):
        self.assertIn("unknown theme", self.error("PORT", "--only", "demo1", "--theme", " , "))

    def test_duplicate_theme(self):
        self.assertIn("twice", self.error("PORT", "--theme", "hud,neon,hud", "--screens", "shots"))

    def test_several_themes_need_screens(self):
        self.assertIn("--screens", self.error("PORT", "--only", "demo1", "--theme", "hud,neon"))

    def test_several_themes_lay_out_no_sheet(self):
        self.assertIn("no sheet", self.error("PORT", "out.png", "--theme", "hud,neon", "--screens", "shots"))

    def test_only_picks_shots(self):
        self.assertEqual(self.parse("PORT", "--only", "demo2, empty").names, ["demo2", "empty"])

    def test_unknown_shot(self):
        self.assertIn("nope", self.error("PORT", "--only", "demo1,nope"))

    def test_sheet_needs_out_or_only(self):
        self.assertIn("--only", self.error("PORT"))

    def test_from_takes_out_as_first_positional(self):
        a = self.parse("--from", "shots", "out.png")
        self.assertEqual(a.out, "out.png")


if __name__ == "__main__":
    unittest.main()
