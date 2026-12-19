# Neon fonts

Smooth VLW fonts embedded in `src/ui/fonts/*.h`, generated from the TTFs here. Licence: OFL 1.1; see OFL-*.txt.
Orbitron has the Reserved Font Name "Orbitron", Rajdhani none: see "Fonts and licences" in the main README.
Regenerate from the repo root (needs Python with Pillow):

```
python tools/make_vlw.py tools/fonts/Orbitron-wght.ttf src/ui/fonts/orbitron_bold_16.h kOrbitronBold16 --px 16 --wght 700
python tools/make_vlw.py tools/fonts/Orbitron-wght.ttf src/ui/fonts/orbitron_bold_11.h kOrbitronBold11 --px 11 --wght 700
python tools/make_vlw.py tools/fonts/Rajdhani-Bold.ttf src/ui/fonts/rajdhani_bold_24.h kRajdhaniBold24 --px 24
python tools/make_vlw.py tools/fonts/Rajdhani-Bold.ttf src/ui/fonts/rajdhani_bold_17.h kRajdhaniBold17 --px 17
python tools/make_vlw.py tools/fonts/Rajdhani-Bold.ttf src/ui/fonts/rajdhani_bold_44.h kRajdhaniBold44 --px 44 --chars "0123456789%-"
python tools/make_vlw.py tools/fonts/Rajdhani-Bold.ttf src/ui/fonts/rajdhani_bold_80.h kRajdhaniBold80 --px 80 --chars "0123456789%-"
```
