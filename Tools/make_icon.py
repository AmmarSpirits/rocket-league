"""Draws the application icon (original artwork): a ball with a rocket slipstream. python3 Tools/make_icon.py"""
import math
import os

from PIL import Image, ImageDraw, ImageFilter

N = 1024
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def glow(layer, r):
    return Image.alpha_composite(layer.filter(ImageFilter.GaussianBlur(r)), layer)


def hexagon(cx, cy, r, turn=0.0):
    return [(cx + r * math.cos(math.radians(60 * k + turn)), cy + r * math.sin(math.radians(60 * k + turn))) for k in range(6)]


img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
plate = Image.new("RGBA", (N, N))
d = ImageDraw.Draw(plate)
for y in range(N):  # deep blue to dark orange, bottom left to top right
    t = y / N
    d.line([(0, y), (N, y)], fill=(int(10 + 10 * t), int(20 + 22 * (1 - t)), int(52 + 40 * (1 - t)), 255))
mask = Image.new("L", (N, N), 0)
ImageDraw.Draw(mask).rounded_rectangle((24, 24, N - 24, N - 24), 200, fill=255)
img.paste(plate, (0, 0), mask)

trail = Image.new("RGBA", (N, N), (0, 0, 0, 0))
d = ImageDraw.Draw(trail)
for w, y0, y1, colour in ((150, 0, 0, (255, 92, 14, 255)), (92, -128, -70, (255, 160, 60, 255)), (92, 128, 70, (30, 120, 255, 255))):
    # slanted wedges that start behind the ball and thin out to the lower left
    x1, y1b, x0, y0b = 600, 430 + y1, 70, 930 + y0
    nx, ny = (y1b - y0b), -(x1 - x0)
    l = math.hypot(nx, ny)
    nx, ny = nx / l, ny / l
    d.polygon([(x0, y0b), (x1 + nx * w / 2, y1b + ny * w / 2), (x1 - nx * w / 2, y1b - ny * w / 2)], fill=colour)
trail.putalpha(Image.composite(trail.getchannel("A"), Image.new("L", (N, N), 0), mask))
img = Image.alpha_composite(img, glow(trail, 26))

ball = Image.new("RGBA", (N, N), (0, 0, 0, 0))
d = ImageDraw.Draw(ball)
cx, cy, r = 632, 396, 262
d.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(232, 238, 246, 255))
d.polygon(hexagon(cx, cy, 104, 30), fill=(24, 32, 50, 255))
for k in range(6):  # seams from the middle panel to the edge, and dark panels cut by the outline
    a = math.radians(60 * k + 30)
    d.line([(cx + 104 * math.cos(a), cy + 104 * math.sin(a)), (cx + r * math.cos(a), cy + r * math.sin(a))], fill=(24, 32, 50, 255), width=22)
    b = math.radians(60 * k)
    d.polygon(hexagon(cx + 262 * math.cos(b), cy + 262 * math.sin(b), 92, 30), fill=(24, 32, 50, 255))
rim = Image.new("L", (N, N), 0)
ImageDraw.Draw(rim).ellipse((cx - r, cy - r, cx + r, cy + r), fill=255)
ball.putalpha(rim)
ImageDraw.Draw(ball).ellipse((cx - r, cy - r, cx + r, cy + r), outline=(120, 205, 255, 255), width=20)
img = Image.alpha_composite(img, glow(ball, 14))

out = os.path.join(ROOT, "Build", "Windows")
os.makedirs(out, exist_ok=True)
img.resize((256, 256), Image.LANCZOS).save(os.path.join(out, "Application.ico"), sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
