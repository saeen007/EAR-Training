#!/usr/bin/env python3
"""Draw docs/media/social.png (1200x630), the website's link-preview image:
the FM-1 screen from the real firmware plus the title. (The Firmware Hub card,
docs/card.png, is a plain 240x240 capture of the startup screen.)
Needs Pillow, the Inter font and host test screenshots (run host/run_tests.sh first)."""
import pathlib
from PIL import Image, ImageDraw, ImageFont, ImageFilter
ROOT = pathlib.Path(__file__).resolve().parent.parent
F = "/usr/share/fonts/opentype/inter/"
W, H = 1200, 630
BG, PANEL, AMBER, INK, DIM, CYAN = (15, 16, 18), (27, 28, 31), (242, 163, 58), (236, 233, 227), (168, 165, 158), (92, 200, 224)
im = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(im)
# warm glow behind the device
glow = Image.new("RGB", (W, H), BG); gd = ImageDraw.Draw(glow)
gd.ellipse((40, 60, 600, 600), fill=(52, 38, 20)); glow = glow.filter(ImageFilter.GaussianBlur(90))
im.paste(glow); d = ImageDraw.Draw(im)
# device with the filter page from the firmware
shot = Image.open(ROOT / "out/shots/19_edit_filter_curve.ppm").convert("RGB").resize((432, 432), Image.NEAREST)
x0, y0 = 86, 99
d.rounded_rectangle((x0 - 30, y0 - 30, x0 + 432 + 30, y0 + 432 + 30), 30, fill=PANEL, outline=(46, 48, 53), width=2)
d.rounded_rectangle((x0 - 9, y0 - 9, x0 + 432 + 9, y0 + 432 + 9), 13, fill=(42, 44, 48))
im.paste(shot, (x0, y0))
# text
tx = 610
d.text((tx, 150), "FIRMWARE FOR THE M-VAVE FM-1", font=ImageFont.truetype(F + "Inter-SemiBold.otf", 20), fill=AMBER)
t = ImageFont.truetype(F + "InterDisplay-Bold.otf", 92)
d.text((tx - 4, 186), "EAR", font=t, fill=INK)
d.text((tx - 4, 286), "TRAINING", font=t, fill=AMBER)
b = ImageFont.truetype(F + "Inter-Regular.otf", 25)
d.text((tx, 408), "Hear a sound. Rebuild it with the knobs.", font=b, fill=DIM)
d.text((tx, 446), "16 lessons · 71 sounds · try it in your browser", font=b, fill=DIM)
im.save(ROOT / "docs/media/social.png", optimize=True)
print("docs/media/social.png")
