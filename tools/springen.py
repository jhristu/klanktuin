"""Alpine artwork for Galop! on the same 233×233 grid as the other arcade games."""
import math
import random

from PIL import Image, ImageDraw


class Canvas:
    def __init__(self):
        self.image = Image.new("RGBA", (233, 233))
        self.draw = ImageDraw.Draw(self.image)

    def rect(self, color, *bounds):
        self.draw.rectangle(bounds, color)

    def poly(self, color, *points):
        self.draw.polygon(points, color)

    def oval(self, color, x, y, w, h):
        self.draw.ellipse((x-w, y-h, x+w, y+h), color)

    def line(self, color, width, *points):
        self.draw.line(points, color, width, joint="curve")


# Hoof travel, lift and knee deflection in screen pixels. Each planted hoof
# retreats 10 screen pixels per pose, matching FrameTravel in horse.cpp.
HIND = [(13, 0, -6), (3, 0, -7), (-7, 0, -6), (-17, 0, -4),
        (-28, 5, -2), (-36, 16, -1), (-33, 25, -5), (-21, 28, -10),
        (-5, 25, -13), (11, 20, -14), (21, 14, -12), (20, 6, -9)]
FORE = [(17, 0, 1), (7, 0, 1), (-3, 0, 0), (-13, 0, 0),
        (-23, 8, 3), (-26, 17, 9), (-21, 22, 16), (-10, 24, 21),
        (7, 25, 20), (26, 23, 12), (34, 17, 4), (27, 7, 2)]

# Outline, shade, coat, rim, mane, glint and saddlecloth.
COATS = [
    ("#292037", "#804234", "#b75730", "#fa9445", "#302236", "#5b3543", "#20b6aa"),
    ("#31283f", "#a19192", "#ebdbbf", "#fff3d3", "#473350", "#795368", "#ef5074"),
    ("#171427", "#33334e", "#535374", "#979bc1", "#222038", "#625673", "#ffb522"),
]


def horse(frame, colors):
    c = Canvas()
    p, e, r, line = c.poly, c.oval, c.rect, c.line
    dark, shade, coat, lit, hair, glint, cloth = colors
    jump = frame >= 12
    y = 138 if jump else 138 + (0, 1, 2, 1, 0, 1, 2, 1, 0, -1, -2, -2)[frame]
    wave = round(2*math.sin(frame*math.tau/12))
    for near in (False, True):
        for front in (False, True):
            x = (70 if front else 49) + (2 if near else -2)
            if jump:
                # Fold the forelegs first, then reach forward for the landing.
                reach = frame == (14 if front else 12)
                knee = (x+(9 if front else -6), 153 if reach else 149)
                toe = knee[0] + ((7 if reach else -10) if front else (-9 if reach else 7))
                ankle = 162 if reach else (154 if front else 158)
            else:
                beat = (4 if front else 0) + (2 if near else 0)
                dx, lift, bend = (FORE if front else HIND)[(frame-beat) % 12]
                toe, ankle = x+dx//2, 167-lift//2
                knee = ((x+toe+bend)//2, (y+4+ankle)//2-lift//16)
            for color, width in [(dark, 6), (coat if near else shade, 4)]:
                line(color, width, x, y+4, *knee)
                e(color, *knee, width//2-1, width//2-1)
                line(color, width-1, *knee, toe, ankle)
            line("#fff7da" if near else "#db9978", 3, toe, ankle,
                 toe+(knee[0]-toe)//3, ankle+(knee[1]-ankle)//3)
            r(dark, toe-2, ankle, toe+3, ankle+2)

    # Tail, haunches and the arch of the neck.
    t = y+wave
    p(dark, 49,y+4, 42,y-4, 36,t-4, 30,t, 24,t-1, 29,t+4, 35,t+4,
      28,t+8, 23,t+8, 28,t+11, 34,t+10, 43,y+4)
    p(hair, 45,y+1, 40,y-3, 36,t-3, 29,t+1, 38,t+1, 31,t+9, 41,y+3)
    line(glint, 2, 32,t, 38,t-2, 42,y-1)
    for color, i in [(dark, 2), (shade, 0)]:
        e(color, 50, y+3, 8+i, 8+i)
        e(color, 67, y+3, 8+i, 8+i)
        r(color, 49, y-3-i, 68, y+10+i)
        p(color, 58-i,y, 72-i,y-17-i, 80+i,y-15, 74+i,y+4, 66,y+9)
    e(coat, 50, y+2, 8, 7)
    e(coat, 68, y+2, 7, 6)
    p(coat, 48,y-4, 62,y-3, 74,y-18, 79,y-12, 70,y+6, 53,y+6)
    line(lit, 2, 44,y, 48,y-4, 53,y-4)
    p(dark, 52,y-5, 69,y-5, 66,y+5, 62,y+7, 53,y+5)
    p(cloth, 53,y-3, 67,y-3, 65,y+4, 61,y+5, 54,y+4)
    line("#fff7da", 1, 54,y+3, 61,y+4, 65,y+3)
    r(dark, 53, y-6, 65, y-3)
    r("#865045", 55, y-6, 63, y-5)
    r("#ffc360", 60, y, 62, y+2)

    h = y-17
    p(dark, 79,h-3, 71,h-4, 64,h+1, 55,h+1+wave, 59,h+5, 65,h+5,
      59,h+9, 54,h+8+wave, 59,h+12, 66,h+12, 74,h+6)
    p(hair, 76,h-2, 71,h-3, 64,h+2, 58,h+2+wave, 62,h+4, 68,h+3, 60,h+10, 66,h+10, 73,h+4)
    line(glint, 1, 62,h+2, 66,h+2, 71,h-2)
    p(dark, 70,h+4, 73,h-6, 80,h-6, 94,h+6, 92,h+11, 86,h+12, 73,h+7)
    p(coat, 71,h+4, 74,h-4, 80,h-4, 92,h+6, 89,h+10, 74,h+6)
    p(lit, 84,h+6, 88,h+4, 92,h+7, 90,h+10, 86,h+10)
    p(dark, 71,h, 70,h-11, 77,h-6, 83,h-11, 83,h-3)
    p(lit, 73,h-3, 72,h-8, 76,h-4)
    p("#fff7da", 81,h-4, 84,h-1, 85,h+5, 82,h+4)
    p(hair, 69,h, 74,h-6, 83,h-5, 79,h-1, 75,h+1, 76,h-2)
    e(dark, 78, h+3, 2, 2)
    r("#fff7da", 78, h+1, 79, h+2)
    r(dark, 88, h+6, 89, h+7)
    line(dark, 1, 84,h+9, 86,h+10, 89,h+10)
    if jump:
        return c.image.rotate((12, 0, -9)[frame-12], center=(60, 142))
    return c.image


def horse_frames():
    for colors in COATS:
        for frame in range(15):
            yield horse(frame, colors)


# Obstacles use the same ground anchor (64, 170) as the horse.
def hurdle():
    c = Canvas()
    for x in (53, 74):
        c.rect("#52293b", x-3, 144, x+3, 168)
        c.rect("#d63e39", x-2, 145, x+2, 167)
        c.rect("#ff9354", x-2, 145, x-1, 167)
        c.rect("#52293b", x-4, 166, x+4, 169)
        c.oval("#613543", x, 143, 3, 3)
        c.oval("#ffc360", x, 143, 2, 2)
    for y in (147, 157):
        c.rect("#632d39", 50, y, 77, y+6)
        c.rect("#fff7da", 51, y+1, 76, y+4)
        for x in (52, 62, 72):
            c.poly("#e74432", x,y+1, x+4,y+1, x+2,y+4, x-2,y+4)
    return c.image


def hay():
    c = Canvas()
    c.rect("#653237", 47, 147, 80, 169)
    c.rect("#ed9119", 48, 148, 79, 166)
    c.rect("#ffd75c", 48, 148, 79, 152)
    rng = random.Random(71)
    for _ in range(27):
        x, y = rng.randrange(48, 76), rng.randrange(151, 167)
        c.line(rng.choice(["#cc661a", "#ffe473", "#ffba1f"]), 1, x,y, x+3,y-1)
    for x in (55, 72):
        c.rect("#633428", x-1, 147, x+1, 169)
        c.rect("#a55626", x-1, 148, x-1, 166)
    return c.image


def logs():
    c = Canvas()
    for x, y in [(52, 162), (64, 162), (76, 162), (58, 152), (70, 152)]:
        for radius, color in [(7, "#542c24"), (6, "#9c4524"), (5, "#ffbc6c"),
                              (3, "#b75b2d"), (2, "#ed9347"), (1, "#8b4329")]:
            c.oval(color, x, y, radius, radius)
        c.line("#733326", 1, x+1,y-2, x+4,y-4)
    return c.image


def water():
    c = Canvas()
    c.oval("#443344", 64, 164, 21, 6)
    c.oval("#07678c", 64, 164, 19, 5)
    c.oval("#38c7db", 64, 165, 18, 3)
    for x, y in [(52, 164), (59, 166), (68, 163)]:
        c.line("#e4fff9", 1, x,y, x+6,y)
    for x in (47, 78):
        c.rect("#372139", x, 149, x+1, 162)
        c.poly("#ff4937", x,149, x+7,151, x,154)
    return c.image


def star():
    c = Canvas()
    c.poly("#ffc360", 7,0, 9,4, 14,5, 10,8, 11,13, 7,10, 2,13, 3,8, 0,5, 5,4)
    return c.image


def landscape(weather):
    c = Canvas()
    p, e, r = c.poly, c.oval, c.rect
    rng = random.Random(3)
    # Relight a single course so the picker and ride share every landmark.
    sky, horizon, cloud, rock, face, snow, ridge, pine, rail, post, track, edge, verge = {
        "sunset": ((81,78,139), (255,179,107), "#ffcf98", "#965979", "#714973",
                   "#ffc58b", "#514773", "#355668", "#df8971", "#ffbb7a",
                   "#b46b65", "#f79866", "#243649"),
        "day": ((59,142,192), (203,238,216), "#f8f6dd", "#7d9bb2", "#597895",
                "#fff5dc", "#527f89", "#376d68", "#e7b16e", "#ffdf9a",
                "#edac6b", "#ffe19c", "#255354"),
        "rain": ((44,59,92), (163,193,204), "#879fb6", "#7488a2", "#566888",
                 "#bfd5dc", "#435875", "#325063", "#a99486", "#dac6a8",
                 "#77949e", "#aac5ce", "#1c364b"),
    }[weather]
    for y in range(0, 124, 4):
        color = tuple(int(a+(b-a)*min(y, 104)/104) for a, b in zip(sky, horizon))
        r(color, 0, y, 232, y+3)
    if weather != "rain":
        e("#fff3bf", 72, 66, 15, 15)
    for x, y in [(15, 61), (92, 77), (180, 58), (-8, 83), (136, 51)]:
        r(cloud, x, y, x+42, y+2)
        r(cloud, x+6, y-3, x+36, y)
        r(cloud, x+12, y-6, x+25, y)
        r(cloud, x+17, y-8, x+23, y)
    for x, y in [(7, 70), (48, 87), (125, 60), (172, 73), (218, 52)]:
        p(rock, x-70,120, x,y, x+72,120)
        p(face, x,y, x+10,110, x+66,120)
        p(snow, x-20,y+17, x,y, x+19,y+16, x+4,y+9, x+5,y+14, x-5,y+9)
    p(ridge, 0,84, 55,106, 108,95, 141,96, 194,81, 232,94, 232,152, 0,152)
    for x in range(0, 240, 7):
        h = rng.randint(7, 22)+int(abs(120-x)*.16)
        for j in (0, 6, 11):
            p(pine, x-8,124-j, x,125-j-h, x+8,124-j)
    r(pine, 0, 113, 232, 149)
    # Scroll boundaries in pasture(): y=121 for rails and y=150 for dirt.
    for y in (125, 134):
        r(verge, 0, y, 232, y+3)
        r(rail, 0, y, 232, y+1)
    for i in range(10):
        x = 5+i*233//10
        r(verge, x, 121, x+4, 142)
        r(post, x, 121, x+2, 139)
    r(track, 0, 149, 232, 186)
    r(edge, 0, 149, 232, 151)
    for _ in range(43):
        x, y = rng.randrange(224), rng.randrange(154, 185)
        r(edge, x, y, x+rng.randrange(2, 8), y)
    if weather == "rain":
        for x, y in [(23, 171), (89, 158), (152, 181), (207, 165)]:
            e("#91b5c3", x, y, 18, 2)
            r("#ccdde0", x-10, y, x+4, y)
    r(verge, 0, 186, 232, 232)
    for y in range(186, 233, 8):
        for x in range(3, 230, 9):
            if rng.random() < .45:
                x += rng.randrange(-2, 3)
                t = y+rng.randrange(5)
                p(rng.choice([pine, ridge]), x,t+2, x-2,t-1, x+1,t+1, x+4,t-2, x+3,t+2)
                if rng.random() < .21:
                    e("#ffc360", x, t-2, 2, 1)
    return c.image
