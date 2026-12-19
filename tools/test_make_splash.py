import io, os, sys, tempfile, unittest
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
import make_splash


class MakeSplashTest(unittest.TestCase):
    def _src(self, d, size=(400, 300), box=(100, 50, 300, 250), colour=(5, 140, 201)):
        im = Image.new("RGB", size, (0, 0, 0))
        im.paste(colour, box)  # a 200x200 coloured square on black
        p = os.path.join(d, "src.png")
        im.save(p)
        return p

    def test_trims_black_and_fits_the_box(self):
        with tempfile.TemporaryDirectory() as d:
            png, w, h = make_splash.build_png(self._src(d), 260, 192)
            self.assertEqual((w, h), (192, 192))  # square content, limited by the height
            im = Image.open(io.BytesIO(png))
            self.assertEqual(im.size, (192, 192))
            self.assertEqual(im.format, "PNG")
            self.assertNotEqual(im.convert("RGB").getpixel((96, 96)), (0, 0, 0))

    def test_keeps_aspect_for_wide_content(self):
        with tempfile.TemporaryDirectory() as d:
            src = self._src(d, size=(800, 300), box=(100, 100, 700, 200))  # 600x100
            _, w, h = make_splash.build_png(src, 260, 192)
            self.assertEqual(w, 260)
            self.assertAlmostEqual(h, 43, delta=1)

    def test_transparent_background_counts_as_black(self):
        with tempfile.TemporaryDirectory() as d:
            im = Image.new("RGBA", (400, 300), (255, 255, 255, 0))  # transparent, white underneath
            im.paste((5, 140, 201, 255), (100, 50, 300, 250))
            p = os.path.join(d, "t.png")
            im.save(p)
            _, w, h = make_splash.build_png(p, 260, 192)
            self.assertEqual((w, h), (192, 192))

    def test_header_is_a_c_array(self):
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "splash_logo.h")
            make_splash.main([self._src(d), out])
            text = open(out).read()
            self.assertIn("kSplashLogo[]", text)
            self.assertIn("kSplashLogoW = 192", text)
            self.assertIn("kSplashLogoH = 192", text)


if __name__ == "__main__":
    unittest.main()
