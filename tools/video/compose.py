#!/usr/bin/env python3
"""Compose the EAR TRAINING how-to video from record.c's output.

Left: the FM-1 screen, frame by frame from the real firmware. Right: what the
step is, which control to use (it lights up while pressed) and a line on why.
Ends with a card pointing to the emulator and the download.

  compose.py WORKDIR OUT.mp4 VERSION          full render (pipes into ffmpeg)
  compose.py WORKDIR STILLS_DIR VERSION --stills 120,400,900   a few PNGs to check
"""
import os, subprocess, sys
from PIL import Image, ImageDraw, ImageFont

W, H, FPS = 1280, 720, 30
FONTS = "/usr/share/fonts/opentype/inter/"
def font(name, size): return ImageFont.truetype(FONTS + name, size)
F_TITLE, F_BODY, F_CHIP = font("InterDisplay-Bold.otf", 58), font("Inter-Regular.otf", 27), font("Inter-SemiBold.otf", 28)
F_SMALL, F_LABEL, F_END = font("Inter-Medium.otf", 18), font("Inter-SemiBold.otf", 15), font("InterDisplay-Bold.otf", 50)
BG, PANEL, BEZEL = (15, 16, 18), (27, 28, 31), (42, 44, 48)
INK, DIM, FAINT, AMBER, CYAN = (236, 233, 227), (168, 165, 158), (100, 98, 94), (242, 163, 58), (92, 200, 224)
SX, SY, SCALE = 92, 96, 2          # the FM-1 screen, 240 px at 2x
RX = 690                            # right column
END_FRAMES = 4 * FPS
SITE = "saeen007.github.io/EAR-Training"
REPO = "github.com/saeen007/EAR-Training"


def wrap(draw, text, fnt, width):
    lines, line = [], ""
    for word in text.split():
        trial = (line + " " + word).strip()
        if draw.textlength(trial, font=fnt) <= width: line = trial
        else: lines.append(line); line = word
    if line: lines.append(line)
    return lines


def base_frame():
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((SX - 32, SY - 32, SX + 480 + 32, SY + 480 + 70), 26, fill=PANEL, outline=(44, 46, 51), width=2)
    d.rounded_rectangle((SX - 10, SY - 10, SX + 480 + 10, SY + 480 + 10), 14, fill=BEZEL)
    d.text((SX, SY + 480 + 26), "FM-1 SCREEN  ·  REAL FIRMWARE, REAL SOUND", font=F_LABEL, fill=FAINT)
    return im


def caption_layer(cap, step, steps, lit):
    """Right column for one caption; lit = the control is being pressed."""
    im = Image.new("RGB", (W - RX, H), BG)
    d = ImageDraw.Draw(im)
    title, control, body = cap
    d.text((0, 70), "EAR TRAINING  ·  HOW TO PLAY", font=F_LABEL, fill=FAINT)
    d.text((0, 110), f"STEP {step} OF {steps}", font=F_SMALL, fill=AMBER)
    y = 140
    for line in wrap(d, title, F_TITLE, W - RX - 60):
        d.text((0, y), line, font=F_TITLE, fill=INK); y += 66
    y += 18
    if control:
        d.text((0, y), "USE", font=F_LABEL, fill=FAINT)
        tw = d.textlength(control, font=F_CHIP)
        box = (0, y + 24, int(tw) + 44, y + 24 + 56)
        if lit:
            d.rounded_rectangle((box[0] - 4, box[1] - 4, box[2] + 4, box[3] + 4), 14, fill=(80, 56, 22))
            d.rounded_rectangle(box, 11, fill=AMBER)
            d.text((22, y + 34), control, font=F_CHIP, fill=(20, 20, 22))
        else:
            d.rounded_rectangle(box, 11, fill=(30, 33, 36), outline=CYAN, width=2)
            d.text((22, y + 34), control, font=F_CHIP, fill=CYAN)
        y += 24 + 56 + 30
    for line in wrap(d, body, F_BODY, W - RX - 70):
        d.text((0, y), line, font=F_BODY, fill=DIM); y += 39
    # progress dots
    for i in range(steps):
        x = i * 26
        d.rounded_rectangle((x, H - 92, x + 18, H - 86), 3, fill=AMBER if i < step else (48, 50, 55))
    return im


def end_card(version):
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    def centre(y, text, fnt, fill):
        d.text(((W - d.textlength(text, font=fnt)) / 2, y), text, font=fnt, fill=fill)
    centre(170, "EAR TRAINING", F_END, AMBER)
    centre(240, f"Firmware for the M-VAVE FM-1  ·  {version}", F_SMALL, DIM)
    centre(330, "Try it in your browser", F_CHIP, INK)
    centre(372, SITE, F_BODY, CYAN)
    centre(450, "Download, manual and source", F_CHIP, INK)
    centre(492, REPO, F_BODY, CYAN)
    return im


def main():
    work, out, version = sys.argv[1], sys.argv[2], sys.argv[3]
    stills = [int(x) for x in sys.argv[5].split(",")] if len(sys.argv) > 5 and sys.argv[4] == "--stills" else None
    caps, presses, end = [], [], 0
    for line in open(os.path.join(work, "timeline.txt")):
        f = line.rstrip("\n").split("|")
        if f[1] == "CAP": caps.append((int(f[0]), (f[2], f[3], f[4])))
        elif f[1] == "PRESS": presses.append((int(f[0]), f[2], int(f[3])))
        elif f[1] == "END": end = int(f[0])
    nframes = end + END_FRAMES
    base, card = base_frame(), end_card(version)
    cache = {}
    def layer(ci, lit):
        key = (ci, lit)
        if key not in cache: cache[key] = caption_layer(caps[ci][1], ci + 1, len(caps), lit)
        return cache[key]

    raw = open(os.path.join(work, "frames.raw"), "rb")
    N = 240 * 240 * 3
    enc = None
    if not stills:
        os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
        tmp = out[:-4] + ".part.mp4"
        enc = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error",
            "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-",
            "-f", "s16le", "-ar", "44100", "-ac", "2", "-i", os.path.join(work, "audio.raw"),
            "-af", "volume=3.6,alimiter=limit=0.9,apad", "-shortest",
            "-c:v", "libx264", "-crf", "20", "-preset", "veryfast", "-pix_fmt", "yuv420p",
            "-c:a", "aac", "-b:a", "160k", "-movflags", "+faststart", tmp], stdin=subprocess.PIPE)
    for i in range(nframes):
        if stills and i not in stills: continue
        if i >= end:   # end card, fading in over half a second
            t = min(1.0, (i - end) / 15)
            raw.seek((end - 1) * N); last = compose_live(base, raw.read(N), layer(len(caps) - 1, False))
            frame = Image.blend(last, card, t)
        else:
            raw.seek(i * N)
            ci = max(k for k, (f0, _) in enumerate(caps) if f0 <= i)
            control = caps[ci][1][1]
            lit = any(f0 <= i < f0 + n and (name == control or control.startswith(name.split()[0]) or name in control
                      or (control == "KNOB 1-4" and name.startswith("KNOB")))
                      for f0, name, n in presses)
            right = layer(ci, lit)
            age = i - caps[ci][0]
            if age < 8 and ci > 0:   # crossfade from the previous caption
                right = Image.blend(layer(ci - 1, False), right, age / 8)
            frame = compose_live(base, raw.read(N), right)
        if stills: frame.save(os.path.join(out, f"still_{i:04d}.png"))
        else: enc.stdin.write(frame.tobytes())
    if enc:
        enc.stdin.close()
        if enc.wait() != 0: sys.exit("ffmpeg failed")
        os.replace(out[:-4] + ".part.mp4", out)


def compose_live(base, rgb, right):
    frame = base.copy()
    screen = Image.frombytes("RGB", (240, 240), rgb).resize((480, 480), Image.NEAREST)
    frame.paste(screen, (SX, SY))
    frame.paste(right, (RX, 0))
    return frame


if __name__ == "__main__":
    main()
