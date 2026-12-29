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

The Tab5's larger fonts, in `src/ui/wide/fonts/` (Share Tech Mono has the Reserved Font Name "Share",
Josefin Sans "Josefin Sans"):

```
python tools/make_vlw.py tools/fonts/Orbitron-wght.ttf src/ui/wide/fonts/orbitron_bold_18.h kOrbitronBold18 --px 18 --wght 700
python tools/make_vlw.py tools/fonts/Orbitron-wght.ttf src/ui/wide/fonts/orbitron_bold_30.h kOrbitronBold30 --px 30 --wght 700
python tools/make_vlw.py tools/fonts/Orbitron-wght.ttf src/ui/wide/fonts/orbitron_medium_36.h kOrbitronMedium36 --px 36 --wght 500
python tools/make_vlw.py tools/fonts/Orbitron-wght.ttf src/ui/wide/fonts/orbitron_medium_54.h kOrbitronMedium54 --px 54 --wght 500 --chars "0123456789%-+.:>hmFULIDE "
python tools/make_vlw.py tools/fonts/Orbitron-wght.ttf src/ui/wide/fonts/orbitron_medium_100.h kOrbitronMedium100 --px 100 --wght 500 --chars "0123456789-"
python tools/make_vlw.py tools/fonts/Rajdhani-Bold.ttf src/ui/wide/fonts/rajdhani_bold_28.h kRajdhaniBold28 --px 28
python tools/make_vlw.py tools/fonts/Rajdhani-Bold.ttf src/ui/wide/fonts/rajdhani_bold_42.h kRajdhaniBold42 --px 42
python tools/make_vlw.py tools/fonts/Rajdhani-Bold.ttf src/ui/wide/fonts/rajdhani_bold_64.h kRajdhaniBold64 --px 64 --chars "0123456789%-+.:>hmFULIDE "
python tools/make_vlw.py tools/fonts/Rajdhani-Bold.ttf src/ui/wide/fonts/rajdhani_bold_170.h kRajdhaniBold170 --px 170 --chars "0123456789-"
python tools/make_vlw.py tools/fonts/ShareTechMono-Regular.ttf src/ui/wide/fonts/sharetechmono_20.h kShareTechMono20 --px 20
python tools/make_vlw.py tools/fonts/ShareTechMono-Regular.ttf src/ui/wide/fonts/sharetechmono_26.h kShareTechMono26 --px 26
python tools/make_vlw.py tools/fonts/ShareTechMono-Regular.ttf src/ui/wide/fonts/sharetechmono_34.h kShareTechMono34 --px 34
python tools/make_vlw.py tools/fonts/BarlowCondensed-SemiBold.ttf src/ui/fonts/barlow_condensed_13.h kBarlowCondensed13 --px 13
python tools/make_vlw.py tools/fonts/BarlowCondensed-SemiBold.ttf src/ui/fonts/barlow_condensed_17.h kBarlowCondensed17 --px 17
python tools/make_vlw.py tools/fonts/BarlowCondensed-SemiBold.ttf src/ui/fonts/barlow_condensed_24.h kBarlowCondensed24 --px 24
python tools/make_vlw.py tools/fonts/BarlowCondensed-SemiBold.ttf src/ui/fonts/barlow_condensed_30.h kBarlowCondensed30 --px 30
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/fonts/josefin_sans_13.h kJosefin13 --px 13 --wght 600
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/fonts/josefin_sans_17.h kJosefin17 --px 17 --wght 600
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/fonts/josefin_sans_24.h kJosefin24 --px 24 --wght 500
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/fonts/josefin_sans_26.h kJosefin26 --px 26 --wght 300 --chars "0123456789-+%"
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/fonts/josefin_sans_36.h kJosefin36 --px 36 --wght 300 --chars "0123456789-+%"
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/fonts/josefin_sans_46.h kJosefin46 --px 46 --wght 300 --chars "0123456789-+%"
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/fonts/josefin_sans_70.h kJosefin70 --px 70 --wght 300 --chars "0123456789-+%"
python tools/make_vlw.py tools/fonts/BarlowCondensed-SemiBold.ttf src/ui/wide/fonts/barlow_condensed_24.h kBarlowCondensed24 --px 24
python tools/make_vlw.py tools/fonts/BarlowCondensed-SemiBold.ttf src/ui/wide/fonts/barlow_condensed_30.h kBarlowCondensed30 --px 30
python tools/make_vlw.py tools/fonts/BarlowCondensed-SemiBold.ttf src/ui/wide/fonts/barlow_condensed_36.h kBarlowCondensed36 --px 36
python tools/make_vlw.py tools/fonts/BarlowCondensed-SemiBold.ttf src/ui/wide/fonts/barlow_condensed_46.h kBarlowCondensed46 --px 46
python tools/make_vlw.py tools/fonts/BarlowCondensed-SemiBold.ttf src/ui/wide/fonts/barlow_condensed_64.h kBarlowCondensed64 --px 64
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/wide/fonts/josefin_sans_20.h kJosefinSans20 --px 20 --wght 600
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/wide/fonts/josefin_sans_27.h kJosefinSans27 --px 27 --wght 600
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/wide/fonts/josefin_sans_32.h kJosefinSans32 --px 32 --wght 600
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/wide/fonts/josefin_sans_40.h kJosefinSans40 --px 40 --wght 500
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/wide/fonts/josefin_sans_62.h kJosefinSans62 --px 62 --wght 300 --chars "0123456789%-+.:>hmFULIDE "
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/wide/fonts/josefin_sans_96.h kJosefinSans96 --px 96 --wght 300 --chars "0123456789-"
python tools/make_vlw.py tools/fonts/JosefinSans-wght.ttf src/ui/wide/fonts/josefin_sans_160.h kJosefinSans160 --px 160 --wght 300 --chars "0123456789-"
```
