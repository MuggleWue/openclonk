#!/usr/bin/env python3
"""Draw the symbols of the game (icon sheets, goals, rules, HUD and menu icons).

All symbols share one style: the round line strokes of StartupSymbol
(src/gui/C4StartupRail.cpp) on a unit square, light on a soft shadow, with a few
colors that carry a meaning. Pictures of things that exist in the game world are
content and are not drawn here. Never edit the PNGs by hand; change this script:

    python3 tools/icon/render_symbols.py             # write all PNGs
    python3 tools/icon/render_symbols.py --check     # only list files that differ
    python3 tools/icon/render_symbols.py --preview symbols.png   # overview

Needs Pillow.
"""
from __future__ import annotations

import argparse
import math
from pathlib import Path
import re
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
PLANET = ROOT / "planet"
GFX = PLANET / "Graphics.ocg"

# Colors of docs/menu-design.md and the few colors with a meaning
WHITE = (244, 247, 251)
DIM = (184, 196, 212)
ACCENT = (138, 180, 255)
RED = (255, 138, 128)
GREEN = (126, 226, 150)
GOLD = (255, 209, 102)
SILVER = (214, 222, 234)
BRONZE = (232, 160, 112)
ORANGE = (255, 171, 92)
VIOLET = (196, 160, 255)
DARK = (20, 28, 40)
OWNER = (40, 80, 255)  # turned into the color of the player by the engine
NEUTRAL = (248, 248, 248)  # white without the blue tone, which the engine would take for OWNER

STROKE = 0.085
PI = math.pi


class Canvas:
    """RGBA picture addressed in the unit square of one symbol."""

    def __init__(self, px, sub=None):
        if sub:
            self.im, self.ox, self.oy, self.s, self.w = sub
        else:
            self.im = Image.new("RGBA", (px, px))
            self.ox, self.oy, self.s, self.w = 0.0, 0.0, float(px), STROKE

    def sub(self, x, y, size, w=None):
        """The same picture, drawn into a smaller square; w is the stroke width there."""
        return Canvas(0, (self.im, self.ox + x * self.s, self.oy + y * self.s, size * self.s, w or self.w))

    def _xy(self, points):
        return [(self.ox + x * self.s, self.oy + y * self.s) for x, y in points]

    def _put(self, draw, clr, alpha=1.0, erase=False):
        mask = Image.new("L", self.im.size)
        draw(ImageDraw.Draw(mask))
        if alpha < 1:
            mask = mask.point(lambda v: int(v * alpha))
        if erase:
            self.im.putalpha(ImageChops.multiply(self.im.getchannel("A"), ImageChops.invert(mask)))
        else:
            layer = Image.new("RGBA", self.im.size, clr + (0,))
            layer.putalpha(mask)
            self.im.alpha_composite(layer)

    def line(self, *points, clr=WHITE, w=None, close=False, erase=False):
        pts = self._xy(points + (points[:1] if close else ()))
        r = (w or self.w) * self.s / 2

        def draw(d):
            for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
                n = math.hypot(x2 - x1, y2 - y1)
                if n > 0:
                    dx, dy = (y1 - y2) / n * r, (x2 - x1) / n * r
                    d.polygon([(x1 + dx, y1 + dy), (x2 + dx, y2 + dy), (x2 - dx, y2 - dy), (x1 - dx, y1 - dy)], fill=255)
            for x, y in pts:
                d.ellipse([x - r, y - r, x + r, y + r], fill=255)
        self._put(draw, clr, erase=erase)

    def fill(self, points, clr=WHITE, alpha=1.0, erase=False):
        pts = self._xy(points)
        self._put(lambda d: d.polygon(pts, fill=255), clr, alpha, erase)

    def shape(self, points, clr=WHITE, alpha=0.28, w=None):
        """Outline with a light tint of the same color inside"""
        self.fill(points, clr, alpha)
        self.line(*points, clr=clr, w=w, close=True)

    def arc(self, cx, cy, r, a=0.0, b=2 * PI, clr=WHITE, w=None, ry=None):
        self.line(*arc_points(cx, cy, r, a, b, ry), clr=clr, w=w)

    def dot(self, cx, cy, r, clr=WHITE, alpha=1.0, erase=False):
        self.fill(arc_points(cx, cy, r), clr, alpha, erase)

    def text(self, text, cx, cy, height, clr=WHITE, bold=True, max_width=None):
        """Text centered at a point; height is that of a capital letter"""
        size = 200
        font = ImageFont.truetype(str(GFX / ("Inter-Bold.ttf" if bold else "Inter.ttf")), size)
        cap = font.getbbox("H")
        px = height * self.s / (cap[3] - cap[1]) * size
        font = font.font_variant(size=max(1, round(px)))
        cap, box = font.getbbox("H"), font.getbbox(text)
        if max_width and box[2] - box[0] > max_width * self.s:
            return self.text(text, cx, cy, height * max_width * self.s / (box[2] - box[0]) * 0.99, clr, bold)
        x = self.ox + cx * self.s - (box[0] + box[2]) / 2
        y = self.oy + cy * self.s - (cap[1] + cap[3]) / 2
        self._put(lambda d: d.text((x, y), text, font=font, fill=255), clr)


def arc_points(cx, cy, r, a=0.0, b=2 * PI, ry=None):
    n = max(8, int(abs(b - a) * 12))
    return tuple((cx + math.cos(a + (b - a) * i / n) * r, cy + math.sin(a + (b - a) * i / n) * (ry or r)) for i in range(n + 1))


def path(d):
    """Points of an SVG path with absolute M, L and C commands"""
    out, cmd, nums = [], None, []
    for tok in re.findall(r"[MLC]|-?[\d.]+", d):
        if tok in "MLC":
            cmd, nums = tok, []
            continue
        nums.append(float(tok))
        if cmd in "ML" and len(nums) == 2:
            out.append(tuple(nums))
            nums = []
        elif cmd == "C" and len(nums) == 6:
            (x0, y0), (x1, y1, x2, y2, x3, y3) = out[-1], nums
            for i in range(1, 17):
                t, u = i / 16, 1 - i / 16
                out.append((u**3 * x0 + 3 * u * u * t * x1 + 3 * u * t * t * x2 + t**3 * x3,
                            u**3 * y0 + 3 * u * u * t * y1 + 3 * u * t * t * y2 + t**3 * y3))
            nums = []
    return tuple(out)


def rounded(x1, y1, x2, y2, r):
    return (arc_points(x1 + r, y1 + r, r, PI, PI * 1.5) + arc_points(x2 - r, y1 + r, r, PI * 1.5, PI * 2)
            + arc_points(x2 - r, y2 - r, r, 0, PI * 0.5) + arc_points(x1 + r, y2 - r, r, PI * 0.5, PI))


def star_points(cx, cy, r, inner=0.44, n=5):
    return tuple((cx + math.cos(-PI / 2 + PI * i / n) * r * (inner if i % 2 else 1),
                  cy + math.sin(-PI / 2 + PI * i / n) * r * (inner if i % 2 else 1)) for i in range(2 * n))


# ---------------------------------------------------------------------------
# Symbols. Those with the name of a StartupSymbol have the same geometry.

def home(c, clr=WHITE):
    c.line((.08, .5), (.5, .12), (.92, .5), clr=clr)
    c.line((.2, .42), (.2, .88), (.8, .88), (.8, .42), clr=clr)
    c.line((.42, .88), (.42, .62), (.58, .62), (.58, .88), clr=clr)


def play(c, clr=WHITE):
    c.fill(((.24, .12), (.88, .5), (.24, .88)), clr)


def pause(c, clr=WHITE):
    for x in (.3, .7):
        c.line((x, .2), (x, .8), clr=clr, w=.17)


def learn(c, clr=WHITE):
    c.line((.04, .36), (.5, .16), (.96, .36), (.5, .56), clr=clr, close=True)
    c.line((.24, .48), (.24, .74), clr=clr)
    c.line((.76, .48), (.76, .74), clr=clr)
    c.arc(.5, .6, .29, PI * .15, PI * .85, clr=clr)
    c.line((.92, .38), (.92, .72), clr=clr)


def network(c, clr=WHITE):
    c.arc(.5, .5, .42, clr=clr)
    c.arc(.5, .5, .19, clr=clr, ry=.42)
    c.line((.08, .5), (.92, .5), clr=clr)


def person(c, clr=WHITE, fill=None):
    body = arc_points(.5, .92, .34, PI, 2 * PI)
    if fill:
        c.dot(.5, .3, .19, fill)
        c.fill(body, fill)
    c.arc(.5, .3, .19, clr=clr)
    c.line(*body, clr=clr, close=True)


def group(c, clr=WHITE, fill=None):
    if fill:
        c.dot(.36, .32, .17, fill)
        c.fill(arc_points(.36, .88, .29, PI, 2 * PI), fill)
    c.arc(.36, .32, .17, clr=clr)
    c.line(*arc_points(.36, .88, .29, PI, 2 * PI), clr=clr, close=True)
    c.arc(.66, .32, .17, -PI * .5, PI * .5, clr=clr)
    c.arc(.68, .88, .27, -PI * .45, 0, clr=clr)
    c.line((.8, .88), (.95, .88), clr=clr)


def settings(c, clr=WHITE):
    for i, x in enumerate((.68, .32, .58)):
        y = .22 + .28 * i
        c.line((.08, y), (.92, y), clr=clr)
        c.dot(x, y, .11, clr)


def about(c, clr=WHITE):
    c.arc(.5, .5, .42, clr=clr)
    c.dot(.5, .3, .06, clr)
    c.line((.5, .46), (.5, .72), clr=clr)


def notice(c, clr=WHITE):
    c.arc(.5, .5, .42, clr=clr)
    c.line((.5, .27), (.5, .54), clr=clr)
    c.dot(.5, .72, .06, clr)


def notes(c, clr=WHITE):
    c.line((.2, .1), (.8, .1), (.8, .9), (.2, .9), clr=clr, close=True)
    for y, x in ((.32, .66), (.5, .66), (.68, .54)):
        c.line((.34, y), (x, y), clr=clr)


def record(c, clr=WHITE):
    c.arc(.5, .5, .42, clr=clr)
    c.dot(.5, .5, .22, clr)


def gamepad(c, clr=WHITE):
    c.line((.28, .24), (.72, .24), clr=clr)
    c.arc(.28, .48, .24, PI * .75, PI * 1.5, clr=clr)
    c.arc(.72, .48, .24, -PI * .5, PI * .25, clr=clr)
    c.line((.11, .65), (.08, .72), clr=clr)
    c.line((.89, .65), (.92, .72), clr=clr)
    c.arc(.17, .74, .09, PI * .25, PI * 1.1, clr=clr)
    c.arc(.83, .74, .09, -PI * .1, PI * .75, clr=clr)
    c.line((.235, .8), (.37, .66), (.63, .66), (.765, .8), clr=clr)
    c.line((.2, .45), (.4, .45), clr=clr)
    c.line((.3, .35), (.3, .55), clr=clr)
    c.dot(.64, .51, .05, clr)
    c.dot(.76, .39, .05, clr)


def bubble(c, clr=WHITE):
    c.line(*arc_points(.24, .3, .16, PI, PI * 1.5), *arc_points(.76, .3, .16, -PI * .5, 0),
           *arc_points(.76, .54, .16, 0, PI * .5), (.46, .7), (.26, .88), (.26, .7),
           *arc_points(.24, .54, .16, PI * .5, PI), clr=clr, close=True)


def chat(c, clr=WHITE):
    bubble(c, clr)
    for i in (-1, 0, 1):
        c.dot(.5 + .19 * i, .42, .055, clr)


def comment(c, clr=WHITE):
    bubble(c, clr)
    c.line((.28, .34), (.72, .34), clr=clr)
    c.line((.28, .5), (.56, .5), clr=clr)


def league(c, clr=WHITE):
    c.line((.28, .36), (.28, .1), (.72, .1), (.72, .36), clr=clr)
    c.arc(.5, .36, .22, 0, PI, clr=clr)
    c.line((.28, .2), (.1, .2), clr=clr)
    c.arc(.28, .2, .18, PI * .5, PI, clr=clr)
    c.line((.72, .2), (.9, .2), clr=clr)
    c.arc(.72, .2, .18, 0, PI * .5, clr=clr)
    c.line((.5, .58), (.5, .88), clr=clr)
    c.line((.3, .88), (.7, .88), clr=clr)


def lock(c, clr=WHITE, is_open=False):
    c.line((.18, .46), (.82, .46), (.82, .9), (.18, .9), clr=clr, close=True)
    c.line((.3, .46), *arc_points(.5, .3, .2, PI, 2 * PI), clr=clr)
    if not is_open:
        c.line((.7, .3), (.7, .46), clr=clr)
    c.dot(.5, .68, .07, clr)


def unlock(c, clr=WHITE):
    lock(c, clr, True)


def update(c, clr=WHITE):
    c.line((.5, .08), (.5, .62), clr=clr)
    c.line((.28, .42), (.5, .64), (.72, .42), clr=clr)
    c.line((.12, .66), (.12, .88), (.88, .88), (.88, .66), clr=clr)


def clock(c, clr=WHITE):
    c.arc(.5, .5, .42, clr=clr)
    c.line((.5, .24), (.5, .52), (.68, .62), clr=clr)


def join(c, clr=WHITE, arrow=None):
    c.line((.5, .1), (.88, .1), (.88, .9), (.5, .9), clr=clr)
    c.line((.08, .5), (.62, .5), clr=arrow or clr)
    c.line((.42, .3), (.62, .5), (.42, .7), clr=arrow or clr)


def leave(c, clr=WHITE, arrow=None):
    c.line((.5, .1), (.12, .1), (.12, .9), (.5, .9), clr=clr)
    c.line((.38, .5), (.92, .5), clr=arrow or clr)
    c.line((.72, .3), (.92, .5), (.72, .7), clr=arrow or clr)


def star(c, clr=WHITE, alpha=0.0):
    pts = star_points(.5, .53, .45)
    c.fill(pts, clr, alpha)
    c.line(*pts, clr=clr, close=True)


def folder(c, clr=WHITE):
    c.line(*arc_points(.16, .24, .08, PI, PI * 1.5), (.38, .16), (.48, .3), *arc_points(.84, .38, .08, -PI * .5, 0),
           *arc_points(.84, .76, .08, 0, PI * .5), *arc_points(.16, .76, .08, PI * .5, PI), clr=clr, close=True)
    c.line((.08, .46), (.92, .46), clr=clr)


def book(c, clr=WHITE):
    c.line((.5, .24), (.5, .86), clr=clr)
    for s in (-1, 1):
        c.line((.5, .24), (.5 + s * .14, .16), (.5 + s * .42, .16), (.5 + s * .42, .78), (.5 + s * .14, .78), (.5, .86), clr=clr)


def closed_book(c, clr=WHITE):
    c.line((.82, .74), (.28, .74), *arc_points(.28, .82, .08, -PI * .5, -PI * 1.5), (.82, .9), (.82, .1), (.3, .1),
           *arc_points(.3, .2, .1, -PI * .5, -PI), (.2, .82), clr=clr)
    c.line((.4, .32), (.64, .32), clr=clr)


def save(c, clr=WHITE):
    c.line((.12, .12), (.7, .12), (.88, .3), (.88, .88), (.12, .88), clr=clr, close=True)
    c.line((.32, .12), (.32, .34), (.62, .34), (.62, .12), clr=clr)
    c.line((.28, .88), (.28, .58), (.72, .58), (.72, .88), clr=clr)


def slot(c, number, clr=WHITE, number_clr=None):
    """Saved game with its number"""
    c.line((.12, .12), (.7, .12), (.88, .3), (.88, .88), (.12, .88), clr=clr, close=True)
    c.text(str(number), .5, .53, .36, number_clr or clr, max_width=.56)


def warning(c, clr=WHITE):
    c.line((.5, .1), (.94, .86), (.06, .86), clr=clr, close=True)
    c.line((.5, .38), (.5, .6), clr=clr)
    c.dot(.5, .73, .05, clr)


def picture(c, clr=WHITE):
    c.line((.08, .16), (.92, .16), (.92, .84), (.08, .84), clr=clr, close=True)
    c.line((.08, .74), (.36, .46), (.6, .7), (.72, .58), (.92, .76), clr=clr)
    c.dot(.7, .35, .075, clr)


def cube(c, clr=WHITE):
    c.line((.5, .06), (.88, .28), (.88, .72), (.5, .94), (.12, .72), (.12, .28), clr=clr, close=True)
    c.line((.12, .28), (.5, .5), (.88, .28), clr=clr)
    c.line((.5, .5), (.5, .94), clr=clr)


def package(c, clr=WHITE):
    c.line((.08, .14), (.92, .14), (.92, .36), (.08, .36), clr=clr, close=True)
    c.line((.15, .36), (.15, .88), (.85, .88), (.85, .36), clr=clr)
    c.line((.38, .54), (.62, .54), clr=clr)


def question(c, clr=WHITE):
    c.arc(.5, .5, .42, clr=clr)
    c.arc(.5, .38, .13, -PI, PI * .4, clr=clr)
    c.line((.54, .5), (.5, .6), clr=clr)
    c.dot(.5, .74, .055, clr)


def check(c, clr=GREEN, w=.12):
    c.line((.14, .54), (.4, .78), (.86, .24), clr=clr, w=w)


def checks(c, clr=GREEN):
    c.line((.04, .56), (.24, .76), (.6, .28), clr=clr, w=.1)
    c.line((.46, .7), (.54, .76), (.94, .28), clr=clr, w=.1)


def done(c):
    """Check mark in a filled circle, readable on top of another symbol"""
    c.dot(.5, .5, .46, DARK)
    c.arc(.5, .5, .42, clr=GREEN)
    c.line((.3, .52), (.44, .66), (.7, .36), clr=GREEN, w=.11)


def cross(c, clr=RED, w=.12):
    c.line((.2, .2), (.8, .8), clr=clr, w=w)
    c.line((.8, .2), (.2, .8), clr=clr, w=w)


def plus(c, clr=WHITE, w=.12):
    c.line((.5, .16), (.5, .84), clr=clr, w=w)
    c.line((.16, .5), (.84, .5), clr=clr, w=w)


def monitor(c, clr=WHITE):
    c.line(*rounded(.08, .14, .92, .7, .07), clr=clr, close=True)
    c.line((.5, .7), (.5, .88), clr=clr)
    c.line((.3, .88), (.7, .88), clr=clr)


def fps(c, clr=WHITE):
    monitor(c, clr)
    c.text("FPS", .5, .42, .2, clr, max_width=.62)


def laptop(c, clr=WHITE):
    c.line(*rounded(.18, .18, .82, .66, .06), clr=clr, close=True)
    c.line((.06, .82), (.94, .82), clr=clr)


def headphones(c, clr=WHITE):
    c.arc(.5, .5, .38, PI, 2 * PI, clr=clr)
    for x in (.12, .72):
        c.line(*rounded(x, .52, x + .16, .86, .06), clr=clr, close=True)


def music(c, clr=WHITE):
    c.line((.34, .74), (.34, .2), (.84, .1), (.84, .64), clr=clr)
    for x, y in ((.22, .76), (.72, .66)):
        c.arc(x, y, .12, clr=clr)


def keyboard(c, clr=WHITE):
    c.line(*rounded(.05, .24, .95, .78, .09), clr=clr, close=True)
    for x in (.24, .41, .59, .76):
        c.dot(x, .42, .05, clr)
    c.line((.3, .61), (.7, .61), clr=clr)


def mouse(c, clr=WHITE):
    c.line(*arc_points(.5, .36, .26, PI, 2 * PI), *arc_points(.5, .66, .26, 0, PI), clr=clr, close=True)
    c.line((.5, .26), (.5, .4), clr=clr)


def eye(c, clr=WHITE):
    c.line(*path("M.05 .5 C.25 .16 .75 .16 .95 .5 C.75 .84 .25 .84 .05 .5"), clr=clr)
    c.arc(.5, .5, .14, clr=clr)


def flag(c, clr=WHITE, fill=None):
    cloth = path("M.2 .14 C.4 .04 .55 .26 .86 .14 L.86 .56 C.55 .68 .4 .46 .2 .56")
    if fill:
        c.fill(cloth, fill)
    c.line(*cloth, clr=clr)
    c.line((.2, .1), (.2, .92), clr=clr)


def finish_flag(c, clr=WHITE):
    c.line((.16, .1), (.16, .92), clr=clr)
    c.line((.16, .14), (.88, .14), (.88, .58), (.16, .58), clr=clr)
    for i in range(3):
        c.fill([(.16 + .24 * i, .14 + .22 * (i % 2)), (.4 + .24 * i, .14 + .22 * (i % 2)),
                (.4 + .24 * i, .36 + .22 * (i % 2)), (.16 + .24 * i, .36 + .22 * (i % 2))], clr)


def sword(c, clr=WHITE):
    c.line((.24, .76), (.3, .56), (.78, .08), (.92, .08), (.92, .22), (.44, .7), clr=clr, close=True)
    c.line((.16, .56), (.44, .84), clr=clr)
    c.line((.27, .73), (.1, .9), clr=clr)


def swords(c, clr=WHITE):
    for s in (1, -1):
        x = (lambda v: v) if s > 0 else (lambda v: 1 - v)
        c.line((x(.12), .1), (x(.74), .72), clr=clr, w=.1)
        c.line((x(.58), .84), (x(.86), .56), clr=clr)
        c.line((x(.76), .74), (x(.9), .88), clr=clr)


def shield_points():
    return path("M.5 .06 C.62 .14 .76 .18 .88 .18 C.9 .56 .78 .82 .5 .94 C.22 .82 .1 .56 .12 .18 C.24 .18 .38 .14 .5 .06")


def shield(c, clr=WHITE):
    c.line(*shield_points(), clr=clr)


def skull(c, clr=WHITE):
    c.line(*path("M.28 .7 C.04 .6 .04 .08 .5 .08 C.96 .08 .96 .6 .72 .7 L.72 .9 L.28 .9 L.28 .7"), clr=clr)
    for x in (.33, .67):
        c.dot(x, .44, .1, clr)
    for x in (.43, .57):
        c.line((x, .76), (x, .88), clr=clr, w=.06)


def pickaxe(c, clr=WHITE):
    c.line((.14, .9), (.68, .32), clr=clr)
    c.line(*path("M.3 .16 C.56 .1 .88 .34 .88 .72"), clr=clr, w=.11)


def hammer(c, clr=WHITE):
    c.line((.1, .9), (.53, .47), clr=clr, w=.1)
    c.line((.36, .3), (.56, .1), (.9, .44), (.7, .64), clr=clr, close=True)


def axe(c, clr=WHITE):
    c.line((.16, .92), (.66, .14), clr=clr, w=.1)
    c.line(*path("M.6 .24 C.74 .26 .84 .22 .94 .14 C1.0 .4 .88 .66 .62 .74 C.62 .6 .56 .52 .42 .52"), clr=clr)


def wrench(c, clr=WHITE):
    c.line(*path("M.64 .1 C.44 .06 .3 .24 .38 .44 L.1 .74 C.02 .86 .16 .98 .28 .9 L.56 .62 "
                 "C.78 .7 .94 .54 .9 .34 L.74 .48 L.56 .44 L.52 .26 L.64 .1"), clr=clr)


def gem(c, clr=WHITE, alpha=.28):
    c.shape(((.28, .14), (.72, .14), (.94, .4), (.5, .9), (.06, .4)), clr, alpha)
    c.line((.06, .4), (.94, .4), clr=clr)
    c.line((.34, .4), (.5, .88), (.66, .4), (.5, .16), clr=clr, close=True, w=.06)


def crystals(c, clr=ACCENT):
    c.shape(((.5, .06), (.64, .24), (.62, .88), (.38, .88), (.36, .24)), clr)
    c.shape(((.12, .34), (.26, .44), (.36, .88), (.2, .88)), clr)
    c.shape(((.88, .34), (.74, .44), (.64, .88), (.8, .88)), clr)


def coins(c, clr=GOLD, count=3):
    """Up to three stacks of coins"""
    stacks = ((.5, 3), (.17, 2), (.83, 1)) if count >= 3 else ((.32, 2), (.7, 1)) if count == 2 else ((.5, 1),)
    for x, n in stacks:
        for i in range(n):
            y = .8 - .19 * i
            c.fill(arc_points(x, y, .17, ry=.09), clr, 1, erase=True)
            c.fill(arc_points(x, y, .17, ry=.09), clr, .3)
            c.arc(x, y, .17, clr=clr, ry=.09, w=.06)


def money(c, clr=GOLD, amount=5):
    """Coin with more coins behind it, the richer the more"""
    step = .1
    left, bottom = .5 - step * (amount - 1) / 2, .5 + step * (amount - 1) / 2
    for i in reversed(range(amount)):
        x, y = left + step * i, bottom - step * i
        c.dot(x, y, .32, erase=True)
        c.dot(x, y, .28, clr, .28)
        c.arc(x, y, .28, clr=clr, w=.075)
    c.arc(left, bottom, .13, PI * .25, PI * 1.75, clr=clr, w=.075)


def coin(c, clr=GOLD):
    c.dot(.5, .5, .4, clr, .28)
    c.arc(.5, .5, .4, clr=clr)
    c.arc(.5, .5, .19, PI * .25, PI * 1.75, clr=clr)


def heart_points():
    return path("M.5 .9 C.2 .68 .06 .5 .06 .34 C.06 .06 .4 .04 .5 .28 C.6 .04 .94 .06 .94 .34 C.94 .5 .8 .68 .5 .9")


def heart(c, clr=RED, alpha=.5):
    c.shape(heart_points(), clr, alpha)


def broken_heart(c, clr=RED):
    heart(c, clr)
    crack = ((.5, .2), (.4, .42), (.58, .54), (.48, .9))
    c.line(*crack, w=.13, erase=True)


def flame_points():
    return path("M.5 .94 C.22 .94 .12 .74 .16 .56 C.2 .42 .32 .38 .32 .2 C.44 .26 .48 .36 .48 .44 "
                "C.6 .34 .6 .18 .54 .06 C.76 .16 .9 .42 .86 .64 C.84 .82 .7 .94 .5 .94")


def flame(c, clr=ORANGE):
    c.shape(flame_points(), clr, .35)
    c.fill(path("M.52 .86 C.38 .86 .34 .74 .4 .66 C.46 .6 .52 .58 .54 .48 C.66 .56 .72 .84 .52 .86"), GOLD)


def bolt_points():
    return ((.6, .05), (.18, .56), (.46, .56), (.38, .95), (.82, .42), (.54, .42))


def bolt(c, clr=GOLD, alpha=.35):
    c.shape(bolt_points(), clr, alpha)


def drop(c, clr=ACCENT):
    c.shape(path("M.5 .06 C.66 .3 .82 .46 .82 .63 C.82 .82 .68 .94 .5 .94 C.32 .94 .18 .82 .18 .63 C.18 .46 .34 .3 .5 .06"), clr, .35)


def drops(c, clr=WHITE):
    drop(c.sub(.27, .02, .46, .16), clr)
    drop(c.sub(.02, .48, .46, .16), clr)
    drop(c.sub(.52, .48, .46, .16), clr)


def bubbles(c, clr=ACCENT):
    for x, y, r in ((.38, .4, .3), (.76, .7, .17), (.42, .86, .09)):
        c.dot(x, y, r, clr, .28)
        c.arc(x, y, r, clr=clr, w=.07)
    c.arc(.38, .4, .17, PI, PI * 1.4, clr=clr, w=.055)


def bulb(c, clr=WHITE, on=False):
    glass = path("M.38 .7 C.38 .58 .2 .54 .2 .34 C.2 .16 .34 .06 .5 .06 C.66 .06 .8 .16 .8 .34 C.8 .54 .62 .58 .62 .7")
    if on:
        c.fill(glass, clr, .45)
    c.line(*glass, clr=clr, close=True)
    c.line((.4, .82), (.6, .82), clr=clr)
    c.line((.46, .94), (.54, .94), clr=clr)


def crown(c, clr=GOLD):
    c.shape(((.1, .26), (.32, .48), (.5, .14), (.68, .48), (.9, .26), (.82, .82), (.18, .82)), clr)


def tombstone(c, clr=WHITE):
    c.line((.2, .86), *arc_points(.5, .4, .3, PI, 2 * PI), (.8, .86), clr=clr)
    c.line((.08, .88), (.92, .88), clr=clr)
    c.line((.5, .28), (.5, .66), clr=clr)
    c.line((.38, .4), (.62, .4), clr=clr)


def repeat(c, clr=WHITE):
    for t in (0, PI):
        c.arc(.5, .5, .38, t - PI * .82, t - PI * .12, clr=clr)
        a = t - PI * .12
        x, y = .5 + .38 * math.cos(a), .5 + .38 * math.sin(a)
        s = 1 if t == 0 else -1
        c.line((x - .24 * s, y - .02 * s), (x, y), (x + .02 * s, y - .24 * s), clr=clr)


def arrow(c, dx, dy, clr=WHITE, w=None):
    """Arrow in one of the four directions"""
    c.line((.5 - .38 * dx, .5 - .38 * dy), (.5 + .38 * dx, .5 + .38 * dy), clr=clr, w=w or .11)
    c.line((.5 + .06 * dx - .32 * dy, .5 + .06 * dy - .32 * dx), (.5 + .38 * dx, .5 + .38 * dy),
           (.5 + .06 * dx + .32 * dy, .5 + .06 * dy + .32 * dx), clr=clr, w=w or .11)


def flip(c, clr=WHITE):
    c.line((.08, .32), (.86, .32), clr=clr)
    c.line((.26, .12), (.08, .32), (.26, .52), clr=clr)
    c.line((.14, .7), (.92, .7), clr=clr)
    c.line((.74, .5), (.92, .7), (.74, .9), clr=clr)


def expand(c, clr=WHITE):
    for sx in (-1, 1):
        for sy in (-1, 1):
            p = lambda x, y: (.5 + sx * x, .5 + sy * y)
            c.line(p(.14, .14), p(.4, .4), clr=clr)
            c.line(p(.16, .4), p(.4, .4), p(.4, .16), clr=clr)


def braces(c, clr=WHITE):
    for s in (-1, 1):
        x = lambda v: .5 + s * v
        c.line((x(.16), .1), (x(.28), .14), (x(.28), .4), (x(.42), .5), (x(.28), .6), (x(.28), .86), (x(.16), .9), clr=clr)
    c.dot(.5, .5, .06, clr)


def mountain(c, clr=WHITE):
    c.line((.04, .84), (.4, .2), (.62, .58), (.72, .44), (.96, .84), clr=clr, close=True)
    c.line((.28, .42), (.4, .5), (.52, .4), clr=clr)


def hill_star(c, clr=WHITE):
    c.line(*path("M.04 .9 C.3 .9 .32 .58 .5 .58 C.68 .58 .7 .9 .96 .9"), clr=clr, close=True)
    pts = star_points(.5, .28, .24)
    c.fill(pts, GOLD, .35)
    c.line(*pts, clr=GOLD, close=True, w=.065)


def volcano(c, clr=WHITE):
    c.line((.06, .9), (.34, .44), (.66, .44), (.94, .9), clr=clr, close=True)
    c.line((.5, .3), (.5, .08), clr=ORANGE)
    c.line((.32, .3), (.24, .14), clr=ORANGE)
    c.line((.68, .3), (.76, .14), clr=ORANGE)


def snowflake(c, clr=ACCENT):
    for i in range(6):
        a = PI / 6 + PI / 3 * i
        x, y = math.cos(a), math.sin(a)
        c.line((.5, .5), (.5 + .44 * x, .5 + .44 * y), clr=clr, w=.07)
        for b in (a - .5, a + .5):
            c.line((.5 + .24 * x, .5 + .24 * y), (.5 + .38 * math.cos(b), .5 + .38 * math.sin(b)), clr=clr, w=.07)


def cloud(c, clr=WHITE):
    c.line(*path("M.26 .8 C.0 .8 .0 .46 .24 .46 C.26 .14 .66 .1 .74 .4 C1.0 .4 1.0 .8 .76 .8"), clr=clr, close=True)


def storm(c, clr=WHITE):
    cloud(c.sub(.05, -.08, .9), clr)
    c.line((.54, .5), (.38, .72), (.56, .72), (.42, .96), clr=VIOLET, w=.09)


def prohibited(c, clr=RED):
    c.arc(.5, .5, .42, clr=clr)
    c.line((.21, .21), (.79, .79), clr=clr)


def pinwheel(c, clr=WHITE):
    c.line((.5, .5), (.4, .94), clr=clr)
    c.line((.5, .5), (.6, .94), clr=clr)
    for i in range(4):
        a = PI / 4 + PI / 2 * i
        x, y, u, v = math.cos(a), math.sin(a), -math.sin(a), math.cos(a)
        p = lambda r, s: (.5 + r * x + s * u, .42 + r * y + s * v)
        c.line(p(0, 0), p(.42, 0), p(.42, .15), p(.14, .15), clr=clr, w=.065)


def sand_castle(c, clr=GOLD):
    """Two towers with battlements, a gate and a flag; same shape as StartupSymbol::SandCastle"""
    c.shape([(.08, .92), (.08, .5), (.22, .5), (.22, .6), (.36, .6), (.36, .34), (.64, .34), (.64, .6), (.78, .6), (.78, .5), (.92, .5), (.92, .92)], clr, .3)
    c.line((.42, .92), (.42, .8), *arc_points(.5, .8, .08, PI, PI * 2), (.58, .8), (.58, .92), clr=clr)
    c.line((.5, .34), (.5, .06), (.72, .13), (.5, .21), clr=RED)


def egg(c, clr=GREEN):
    c.shape(path("M.5 .06 C.7 .06 .86 .38 .86 .6 C.86 .82 .7 .94 .5 .94 C.3 .94 .14 .82 .14 .6 C.14 .38 .3 .06 .5 .06"), clr, .35)
    c.line((.18, .56), (.34, .46), (.5, .56), (.66, .46), (.82, .56), clr=clr, w=.07)


def ingot(c, clr=GOLD):
    c.shape([(.04, .8), (.16, .5), (.58, .5), (.7, .8)], clr, .4)
    c.line((.16, .5), (.42, .26), (.82, .26), (.96, .54), (.7, .8), clr=clr)
    c.line((.58, .5), (.82, .26), clr=clr)


def plane(c, clr=WHITE):
    c.line(*path("M.92 .08 C.8 .04 .74 .1 .6 .24 L.14 .14 L.06 .22 L.44 .42 L.26 .62 L.1 .6 L.04 .68 L.24 .76 L.32 .96 L.4 .9 "
                 "L.38 .74 L.58 .56 L.78 .94 L.86 .86 L.76 .4 C.9 .26 .96 .2 .92 .08"), clr=clr)


def chest(c, clr=WHITE):
    c.line((.1, .44), *arc_points(.28, .32, .18, PI, PI * 1.5), *arc_points(.72, .32, .18, PI * 1.5, PI * 2), (.9, .88), (.1, .88), clr=clr, close=True)
    c.line((.1, .5), (.4, .5), clr=clr)
    c.line((.6, .5), (.9, .5), clr=clr)
    c.line(*rounded(.4, .42, .6, .62, .04), clr=clr, close=True)


def cannon(c, clr=WHITE):
    c.line((.3, .42), (.8, .1), (.94, .32), (.46, .64), clr=clr)
    c.arc(.3, .68, .2, clr=clr)
    c.dot(.3, .68, .05, clr)
    c.line((.5, .74), (.9, .88), clr=clr)


def locomotive(c, clr=WHITE):
    c.line((.1, .68), (.1, .14), (.46, .14), (.46, .38), (.88, .38), (.88, .68), clr=clr, close=True)
    c.line((.72, .38), (.72, .16), clr=clr, w=.12)
    c.line(*rounded(.2, .24, .36, .42, .02), clr=clr, close=True, w=.06)
    for x in (.26, .54, .8):
        c.dot(x, .8, .12, erase=True)
        c.arc(x, .8, .1, clr=clr)


def cable_car(c, clr=WHITE):
    c.line((.06, .2), (.94, .08), clr=clr)
    c.line((.5, .14), (.5, .36), clr=clr)
    c.line(*rounded(.16, .36, .84, .9, .1), clr=clr, close=True)
    c.line((.16, .64), (.84, .64), clr=clr)
    c.line((.5, .36), (.5, .64), clr=clr)


def film(c, clr=WHITE):
    c.line(*rounded(.08, .16, .92, .84, .07), clr=clr, close=True)
    for y in (.33, .67):
        c.line((.08, y), (.92, y), clr=clr, w=.06)
    for x in (.24, .41, .59, .76):
        c.dot(x, .245, .035, clr)
        c.dot(x, .755, .035, clr)
    c.fill(((.43, .4), (.62, .5), (.43, .6)), clr)


def hand(c, clr=WHITE):
    c.line(*path("M.26 .56 L.26 .26 C.26 .16 .38 .16 .38 .26 L.38 .46 L.38 .16 C.38 .06 .5 .06 .5 .16 L.5 .44 L.5 .18 "
                 "C.5 .08 .62 .08 .62 .18 L.62 .46 L.62 .28 C.62 .18 .74 .18 .74 .28 L.74 .64 C.74 .84 .62 .94 .48 .94 "
                 "C.32 .94 .26 .86 .2 .76 L.08 .56 C.02 .46 .14 .4 .2 .48 L.26 .56"), clr=clr, w=.07)


def grab(c, clr=WHITE):
    c.line((.5, .04), (.5, .22), clr=GREEN, w=.13)
    c.line((.5, .8), (.5, .96), clr=GREEN, w=.13)
    c.line(*rounded(.2, .26, .8, .76, .13), clr=clr, close=True)
    for x in (.35, .5, .65):
        c.line((x, .28), (x, .5), clr=clr, w=.06)


def let_go(c, clr=WHITE):
    hand(c.sub(-.02, 0, .84), clr)
    c.line((.86, .14), (.86, .6), clr=RED, w=.1)
    c.line((.74, .48), (.86, .62), (.98, .48), clr=RED, w=.08)


def palette(c, clr=None):
    for i, k in enumerate((RED, GREEN, ACCENT)):
        a = -PI / 2 + 2 * PI / 3 * i
        seg = ((.5, .5),) + arc_points(.5, .5, .4, a, a + 2 * PI / 3)
        c.fill(seg, clr or k, .45)
        c.line(*seg, clr=clr or k, close=True, w=.065)


def contrast(c, clr=WHITE):
    c.arc(.5, .5, .4, clr=clr)
    c.fill(arc_points(.5, .5, .4, PI * .5, PI * 1.5), clr)


def letters(c, clr=WHITE, hidden=False):
    c.text("abc", .5, .52, .36, clr, max_width=.86)
    if hidden:
        c.line((.12, .84), (.88, .16), w=.22, erase=True)
        c.line((.12, .84), (.88, .16), clr=clr)


def white_flag(c, clr=WHITE):
    flag(c, clr, clr)


def portrait(c, clr=WHITE):
    c.line(*rounded(.1, .1, .9, .9, .1), clr=clr, close=True)
    person(c.sub(.24, .2, .52, .15), clr)


def name_tag(c, clr=WHITE, many=False):
    c.line(*rounded(.14, .06, .86, .32, .08), clr=clr, close=True, w=.065)
    c.line((.3, .19), (.7, .19), clr=clr, w=.065)
    if many:
        person(c.sub(.06, .42, .44, .16), clr)
        person(c.sub(.5, .42, .44, .16), clr)
    else:
        person(c.sub(.21, .4, .58, .13), clr)


def upper_board(c, clr=WHITE):
    monitor(c, clr)
    c.line((.24, .28), (.76, .28), clr=clr)


def clock_monitor(c, clr=WHITE):
    monitor(c, clr)
    clock(c.sub(.33, .25, .34, .16), clr)


def log_monitor(c, clr=WHITE):
    monitor(c, clr)
    c.line((.24, .32), (.6, .32), clr=clr)
    c.line((.24, .5), (.48, .5), clr=clr)


def key_cap(c, clr=WHITE, text=None, symbol=None):
    c.line(*rounded(.1, .1, .9, .9, .16), clr=clr, close=True)
    if text:
        c.text(text, .5, .5, .38, clr)
    if symbol:
        symbol(c.sub(.24, .24, .52, .14), clr)


def jump(c, clr=WHITE):
    c.line(*path("M.14 .86 C.16 .5 .36 .3 .76 .3"), clr=clr, w=.11)
    c.line((.56, .08), (.8, .3), (.56, .52), clr=clr, w=.11)


def upgrade(main, level, clr):
    """Symbol above marks for the level that is reached, out of three"""
    def draw(c):
        main(c.sub(.13, -.02, .74, .1))
        for i in range(3):
            x = .22 + .28 * i
            c.line((x - .08, .94), (x, .84), (x + .08, .94), clr=clr if i < level else DIM, w=.09 if i < level else .04)
    return draw


def bow(c, clr=WHITE):
    c.line(*path("M.3 .06 C.9 .16 .9 .84 .3 .94"), clr=clr)
    c.line((.3, .06), (.3, .94), clr=clr, w=.05)
    c.line((.06, .5), (.94, .5), clr=clr, w=.07)
    c.line((.82, .38), (.95, .5), (.82, .62), clr=clr, w=.07)


# ---------------------------------------------------------------------------
# Combinations

BADGES = {
    "check": lambda c: check(c, w=.2), "cross": lambda c: cross(c, w=.2), "plus": lambda c: plus(c, GREEN, w=.2),
    "clock": lambda c: clock(c, ACCENT), "star": lambda c: c.fill(star_points(.5, .53, .5), GOLD),
    "coin": lambda c: coin(c, GOLD), "repeat": lambda c: repeat(c, ACCENT),
    "question": lambda c: c.text("?", .5, .5, .8, GOLD), "alert": lambda c: c.text("!", .5, .5, .8, GOLD),
    "person": lambda c: person(c, ACCENT), "down": lambda c: arrow(c, 0, 1, GREEN, .16),
    "flame": lambda c: flame(c),
}


def badge(symbol, name, /, **args):
    """Symbol with a small sign at the lower right"""
    def draw(c):
        symbol(c.sub(0, 0, .92), **args)
        c.dot(.76, .76, .29, erase=True)
        BADGES[name](c.sub(.54, .54, .44, .17))
    return draw


def crossed(symbol, clr=DIM, line=None, /, **args):
    """Switched off or not allowed: crossed out, as DrawIcon in C4StartupRail.cpp does"""
    def draw(c):
        symbol(c, clr, **args)
        c.line((.06, .94), (.94, .06), clr=line or clr)
    return draw


def tinted(symbol, clr, /, **args):
    return lambda c: symbol(c, clr, **args)


def number(text, clr=WHITE, bold=True, height=.62, max_width=.92):
    return lambda c: c.text(text, .5, .5, height, clr, bold, max_width)


def medal(rank, clr):
    def draw(c):
        c.line((.3, .06), (.42, .34), clr=clr)
        c.line((.7, .06), (.58, .34), clr=clr)
        c.dot(.5, .62, .31, clr, .28)
        c.arc(.5, .62, .31, clr=clr)
        c.text(str(rank), .5, .62, .27, clr)
    return draw


def rank(index):
    """The 28 signs of the crew ranks: shields in two colors, then four extra signs"""
    if index >= 24:
        clr = (SILVER, GOLD, BRONZE, GOLD)[index - 24]
        return tinted(star, clr, alpha=.5) if index < 26 else tinted(crown, clr)
    clr, sign = (ACCENT, RED)[index // 12], index % 12

    def chevron(c, y, w=.1, depth=.12):
        c.line((.3, y), (.5, y + depth), (.7, y), clr=GOLD, w=w)

    def draw(c):
        c.fill(shield_points(), tuple(v * 2 // 5 for v in clr), .85)
        c.line(*shield_points(), clr=clr)
        if sign == 1:
            c.dot(.5, .56, .11, GOLD)
        elif 2 <= sign <= 4:
            for i in range(sign - 1):
                chevron(c, .5 - .09 * (sign - 2) + .18 * i)
        elif sign in (5, 6):
            chevron(c, .42, .18, .16)
            if sign == 6:
                chevron(c, .28, .08, .16)
        elif sign >= 7:
            places = {7: ((.5, .5),), 8: ((.36, .4), (.62, .62)), 9: ((.34, .38), (.66, .38), (.5, .66)),
                      10: ((.34, .36), (.66, .36), (.36, .64), (.64, .64)), 11: ((.5, .5),)}[sign]
            for x, y in places:
                c.fill(star_points(x, y, .3 if sign == 11 else .19 if sign == 7 else .15), GOLD)
    return draw


def pad_button(letter, clr):
    def draw(c):
        c.dot(.5, .5, .4, clr, .25)
        c.arc(.5, .5, .4, clr=clr)
        c.text(letter, .5, .5, .36, clr)
    return draw


def pad_label(text):
    def draw(c):
        c.fill(rounded(.06, .28, .94, .72, .2), WHITE, .15)
        c.line(*rounded(.06, .28, .94, .72, .2), clr=WHITE, close=True, w=.06)
        c.text(text, .5, .5, .17, WHITE, max_width=.7)
    return draw


def pad_arrow(direction, text):
    def draw(c):
        c.line(*rounded(.22, .14, .78, .5, .17), clr=WHITE, close=True, w=.06)
        c.fill(((.5 + .1 * direction, .32), (.5 - .08 * direction, .22), (.5 - .08 * direction, .42)), WHITE)
        c.text(text, .5, .75, .17, WHITE, max_width=.9)
    return draw


def pad_dpad(dx=None, dy=None):
    def draw(c):
        a, b, o = .36, .64, .08
        c.line((a, o), (b, o), (b, a), (1 - o, a), (1 - o, b), (b, b), (b, 1 - o), (a, 1 - o), (a, b), (o, b), (o, a), (a, a), clr=WHITE, close=True, w=.065)
        if dx is not None:
            x, y = .5 + .26 * dx, .5 + .26 * dy
            c.fill(rounded(x - .12, y - .12, x + .12, y + .12, .03), ACCENT)
    return draw


def pad_stick(letter):
    def draw(c):
        c.arc(.5, .5, .43, clr=DIM, w=.05)
        c.arc(.5, .5, .3, clr=WHITE, w=.07)
        c.text(letter, .5, .5, .27, WHITE)
    return draw


def pad_trigger(text, left):
    def draw(c):
        x = (lambda v: v) if left else (lambda v: 1 - v)
        pts = path("M.86 .1 C.5 .12 .36 .5 .14 .88 L.86 .88 L.86 .1")
        pts = tuple((x(a), b) for a, b in pts)
        c.fill(pts, WHITE, .15)
        c.line(*pts, clr=WHITE, w=.06)
        c.text(text, x(.63), .7, .17, WHITE)
    return draw


# ---------------------------------------------------------------------------
# Rendering

SUPER = 4


def render(symbol, wdt, hgt=None, box=None, shadow=.6):
    """Picture of a symbol. box is the square (x, y, size) in pixels it is drawn into."""
    hgt = hgt or wdt
    if box is None:
        size = min(wdt, hgt)
        box = ((wdt - size) / 2, (hgt - size) / 2, size)
    # a small margin keeps the shadow and the round ends inside
    x, y, size = box
    margin = size * .04
    x, y, size = x + margin, y + margin, size - 2 * margin
    scale = max(SUPER, math.ceil(256 / size))
    canvas = Canvas(1)
    canvas.im = Image.new("RGBA", (wdt * scale, hgt * scale))
    canvas.ox, canvas.oy, canvas.s = x * scale, y * scale, size * scale
    symbol(canvas)
    im = canvas.im
    if shadow:
        alpha = im.getchannel("A")
        blur = alpha.filter(ImageFilter.GaussianBlur(size * scale * .03))
        soft = Image.new("L", im.size)
        soft.paste(blur, (0, round(size * scale * .025)))
        soft = ImageChops.lighter(soft, blur).point(lambda v: int(min(255, v * 1.5) * shadow))
        back = Image.new("RGBA", im.size, (10, 10, 10, 0))
        back.putalpha(soft)
        back.alpha_composite(im)
        im = back
    # premultiplied, so transparent pixels do not darken the edges
    return im.convert("RGBa").resize((wdt, hgt), Image.BOX).convert("RGBA")


OUTPUT: dict[Path, object] = {}  # file -> function that returns the picture


def add(name, make):
    OUTPUT[PLANET / name] = make


def sheet(name, columns, rows, cell, symbols, scales=(1, 2, 4), folder="Graphics.ocg/", **args):
    """Icon sheet (of Graphics.ocg) with its high-resolution versions; None keeps a cell empty"""
    def make(scale):
        size = cell * scale
        im = Image.new("RGBA", (columns * size, rows * size))
        for i, symbol in enumerate(symbols):
            if symbol:
                im.paste(render(symbol, size, **args), (i % columns * size, i // columns * size))
        return im
    for scale in scales:
        add(f"{folder}{name}{'' if scale == 1 else f'.{scale}'}.png", lambda scale=scale: make(scale))


def picture_file(name, symbol, wdt, hgt=None, box=None, scales=(1,), **args):
    """Single picture; wdt and hgt are pixels of the file without a scale"""
    for scale in scales:
        file = name if len(scales) == 1 else name[:-4] + ("" if scale == 1 else f".{scale}") + ".png"
        add(file, lambda scale=scale: render(symbol, wdt * scale, hgt * scale if hgt else None,
                                             tuple(v * scale for v in box) if box else None, **args))


def define_sheets():
    off = lambda s, **a: crossed(s, DIM, **a)
    on = lambda s, **a: tinted(s, ACCENT, **a)

    # order of C4GUI::Icons
    sheet("GUIIcons", 6, 9, 40, [
        shield, tinted(notice, GOLD), clock, badge(network, "clock"), badge(monitor, "star"), laptop,
        badge(laptop, "question"), badge(person, "question"), eye, person, folder, tinted(warning, RED),
        badge(save, "person"), save, settings, badge(settings, "cross"), badge(person, "cross"), badge(person, "clock"),
        question, group, badge(person, "plus"), notes, monitor, headphones,
        keyboard, gamepad, crossed(mouse), mouse, question, cube,
        play, clock, tinted(join, WHITE, arrow=GREEN), tinted(leave, WHITE, arrow=RED), cross, medal(1, GOLD),
        medal(2, GOLD), medal(3, GOLD), medal(4, SILVER), medal(5, SILVER), medal(6, SILVER), medal(7, BRONZE),
        medal(8, BRONZE), medal(9, BRONZE), tinted(star, WHITE), white_flag, swords, badge(person, "check"),
        tinted(star, GOLD, alpha=.5), badge(network, "cross"), eye, done, crossed(chat), pause])
    # order of the extended icons
    sheet("GUIIcons2", 4, 5, 64, [
        off(record), on(record), on(group), off(group),
        off(league), on(league), off(network), on(network),
        league, tinted(group, DIM), off(group), on(lock),
        unlock, lock, update, chat,
        gamepad, comment, None, None])
    sheet("ControllerIcons", 19, 1, 100, [
        pad_button("A", GREEN), pad_label("BACK"), pad_arrow(-1, "BACK"), pad_button("B", RED),
        pad_dpad(0, 1), pad_dpad(-1, 0), pad_dpad(), pad_dpad(1, 0), pad_dpad(0, -1),
        pad_label("LB"), pad_stick("L"), pad_trigger("LT", True), pad_label("RB"), pad_stick("R"), pad_trigger("RT", False),
        pad_label("START"), pad_arrow(1, "START"), pad_button("X", ACCENT), pad_button("Y", GOLD)], scales=(1,))

    pair = lambda s, **a: [off(s, **a), badge(s, "check", **a)]
    sheet("Options", 25, 1, 35, [settings, *pair(music), *pair(upper_board), *pair(fps), *pair(name_tag), *pair(name_tag, many=True),
                                 *pair(mouse), *pair(portrait), *pair(clock_monitor), *pair(headphones),
                                 *pair(key_cap, symbol=jump), *pair(key_cap, text="A"), *pair(log_monitor)])
    sheet("Menu", 10, 3, 35, [save, None, None, None, tinted(star, GOLD, alpha=.5), notes, white_flag, swords, monitor, None,
                              *[lambda c, i=i: slot(c, i, WHITE, ACCENT) for i in range(1, 11)],
                              *[lambda c, i=i: slot(c, i, DIM) for i in range(1, 11)]])
    # The engine takes the large version: the crew list draws it larger than its own size
    sheet("Rank", 28, 1, 16, [rank(i) for i in range(28)], scales=(1, 8))
    sheet("StartupOptionIcons", 6, 1, 32, [settings, monitor, headphones, keyboard, gamepad, network])
    sheet("Arrow", 4, 1, 64, [tinted(arrow_to(*d), GREEN if i == 0 else RED if i == 1 else WHITE) for i, d in enumerate(((0, -1), (0, 1), (-1, 0), (1, 0)))], scales=(1,))
    sheet("AchvDone", 3, 1, 48, [tinted(star, k, alpha=.55) for k in (BRONZE, SILVER, GOLD)])
    for name, symbol in {"Missions.ocf/TreasureHunt.ocs/AchvBars": ingot, "Parkour.ocf/Boomshire.ocs/AchvChests": chest}.items():
        sheet(name, 3, 1, 48, [tinted(symbol, k) for k in (BRONZE, SILVER, GOLD)], scales=(4,), folder="")
    sheet("Tutorials.ocf/AchvEasterEgg", 1, 1, 48, [egg], scales=(4,), folder="")

    # Categories of scenarios. Animals, plants, vehicles and minerals show things of the game and stay as they are,
    # and so do the pictures of single scenarios (Icon.png).
    scenario = {0: book, 1: closed_book, 12: shield, 13: flag, 14: network, 16: tinted(star, GOLD, alpha=.5), 17: sand_castle, 18: settings,
                21: snowflake, 23: volcano, 24: mountain, 27: storm, 28: cloud, 29: save, 32: tinted(bolt, RED), 33: tinted(bolt, ACCENT),
                41: question, 42: tinted(notice, RED), 43: prohibited, 44: folder}
    scenario.update({i: number(str(i - 1), max_width=.86) for i in range(2, 12)})
    for scale in (1, 2, 4):
        file = f"Graphics.ocg/StartupScenSelIcons{'' if scale == 1 else f'.{scale}'}.png"

        def make(scale=scale, file=file):
            im, size = Image.open(PLANET / file).convert("RGBA"), 24 * scale
            for i, symbol in scenario.items():
                im.paste(render(symbol, size), (i * size, 0))
            return im
        add(file, make)

    for name, symbol, wdt, hgt in (("Crew", tinted(crew, NEUTRAL), 60, 30), ("Flag", tinted(flag, NEUTRAL, fill=OWNER), 64, 64),
                                   ("Player", tinted(person, NEUTRAL, fill=OWNER), 64, 64), ("Captain", tinted(crown, GOLD), 16, 16),
                                   ("Construction", tinted(hammer, WHITE), 16, 16), ("Energy", tinted(bolt, RED, alpha=.8), 11, 17),
                                   ("Wealth", tinted(coin_row, GOLD), 60, 30)):
        box = (-12, -45, 84) if name == "Crew" else (0, 0, 60) if name == "Wealth" else (-3, 0, 17) if name == "Energy" else None
        picture_file(f"Graphics.ocg/{name}.png", symbol, wdt, hgt, box, scales=(1, 2, 4))
    for scale in (1, 2, 4):
        suffix = "" if scale == 1 else f".{scale}"
        add(f"Graphics.ocg/Control{suffix}.png", lambda scale=scale: control_sheet(scale))
        add(f"Graphics.ocg/Gamepad{suffix}.png", lambda scale=scale: gamepad_sheet(scale))
        add(f"Graphics.ocg/GUICheckbox{suffix}.png", lambda scale=scale: checkbox_sheet(scale))
        add(f"Graphics.ocg/GUIBigArrows{suffix}.png", lambda scale=scale: big_arrows(scale))
        add(f"Graphics.ocg/GUISubmenu{suffix}.png", lambda scale=scale: render(tinted(chevron_to(1, 0), WHITE), 8 * scale, 16 * scale, (-2 * scale, 2 * scale, 12 * scale)))
        for name in ("GUIContext", "StartupContext"):
            add(f"Graphics.ocg/{name}{suffix}.png", lambda scale=scale: row(16 * scale, [tinted(chevron_to(1, 0), WHITE), tinted(chevron_to(0, 1), WHITE)]))
    add("Graphics.ocg/Cursor.png", cursor_sheet)
    add("Graphics.ocg/TransformKnob.png", lambda: render(knob, 16))


def arrow_to(dx, dy):
    return lambda c, clr=WHITE, w=None: arrow(c, dx, dy, clr, w)


def chevron_to(dx, dy):
    def draw(c, clr=WHITE):
        p = lambda along, side: (.5 + along * dx - side * dy, .5 + along * dy + side * dx)
        c.line(p(-.16, -.32), p(.16, 0), p(-.16, .32), clr=clr, w=.13)
    return draw


def crew(c, clr=WHITE):
    # three persons next to each other in the lower half of the square
    for x in (.12, .6, .36):
        k = c.sub(x, .54 if x == .36 else .57, .32, .11)
        if x == .36:
            c.sub(x, .54, .32).dot(.5, .3, .27, erase=True)
            c.sub(x, .54, .32).dot(.5, .92, .43, erase=True)
        person(k, clr, OWNER)


def coin_row(c, clr=GOLD):
    for x, y in ((.16, .37), (.5, .37), (.84, .37), (.33, .15), (.67, .15)):
        c.dot(x, y, .11, DARK, .5)
        c.dot(x, y, .11, clr, .35)
        c.arc(x, y, .11, clr=clr, w=.04)


def knob(c):
    c.dot(.5, .5, .42, ACCENT, .5)
    c.arc(.5, .5, .42, clr=WHITE)


def row(size, symbols):
    im = Image.new("RGBA", (size * len(symbols), size))
    for i, symbol in enumerate(symbols):
        im.paste(render(symbol, size), (i * size, 0))
    return im


def control_sheet(scale):
    im = Image.new("RGBA", (400 * scale, 164 * scale))

    def put(symbol, x, y, w, h=None):
        im.paste(render(symbol, w * scale, h * scale if h else None), (x * scale, y * scale))

    def key_set(letters_, x0):
        for text, x, y in zip(letters_, (18, 0, 18, 36), (0, 18, 18, 18)):
            put(lambda c, t=text: key_cap(c, text=t), x0 + x, y, 18)
        put(mouse, x0 + 53, 5, 26)
    key_set("WASD", 0)
    key_set(".AOE", 80)
    stop = lambda c, clr: c.shape(rounded(.2, .2, .8, .8, .08), clr)
    curve = lambda s: lambda c, clr: (c.line((.2, .5 + .3 * s), (.8, .5 - .3 * s), clr=clr, w=.11),
                                      c.line((.4, .5 - .3 * s), (.8, .5 - .3 * s), (.8, .5 + .1 * s), clr=clr, w=.11))
    triangle = lambda s: lambda c, clr: c.shape(((.5, .5 - .32 * s), (.86, .5 + .3 * s), (.14, .5 + .3 * s)), clr)
    commands = [arrow_to(-1, 0), stop, arrow_to(1, 0), curve(1), arrow_to(0, -1), curve(-1), arrow_to(-1, 0), arrow_to(0, 1), arrow_to(1, 0),
                stop, triangle(1), triangle(-1)]
    for i, command in enumerate(commands):
        put(tinted(command, WHITE), 32 * i, 36, 32)
        put(tinted(command, ACCENT), 32 * i, 68, 32)
    put(key_cap, 0, 100, 64)
    put(tinted(key_cap, ACCENT), 64, 100, 64)
    # results of a choice; the mouse has a position of its own (C4GraphicsResource::fctMouse)
    put(check, 128, 100, 32)
    put(cross, 160, 100, 32)
    put(mouse, 197, 101, 26, 30)
    put(tinted(check, RED), 224, 100, 32)
    put(question, 128, 132, 32)
    put(person, 160, 132, 32)
    put(checks, 192, 132, 32)
    return im


def gamepad_sheet(scale):
    im = Image.new("RGBA", (320 * scale, 36 * scale))
    for i in range(4):
        im.paste(render(gamepad, 40 * scale, 36 * scale), ((i * 80 + 10) * scale, 0))
        im.paste(render(number(str(i + 1), ACCENT), 18 * scale), ((i * 80 + 52) * scale, 9 * scale))
    return im


def checkbox_sheet(scale):
    def box(clr, checked):
        def draw(c):
            c.fill(rounded(.1, .1, .9, .9, .2), ACCENT if checked and clr == WHITE else clr, .35 if checked else .12)
            c.line(*rounded(.1, .1, .9, .9, .2), clr=clr, close=True, w=.06)
            if checked:
                c.line((.28, .52), (.44, .68), (.74, .34), clr=clr, w=.11)
        return draw
    return row(32 * scale, [box(WHITE, False), box(WHITE, True), box(DIM, False), box(DIM, True)])


def big_arrows(scale):
    im = Image.new("RGBA", (76 * scale, 40 * scale))
    for i, (direction, clr) in enumerate(((-1, WHITE), (1, WHITE), (-1, ACCENT), (1, ACCENT))):
        im.paste(render(tinted(chevron_to(direction, 0), clr), 19 * scale, 40 * scale, (-6 * scale, 5 * scale, 30 * scale)), (19 * i * scale, 0))
    return im


def cursor_sheet():
    """White with a dark edge; players get a copy in their color. The hot spot is the center of a cell."""
    size, zoom = 50, 8

    def edge(d, points, width=0):
        s = [(x * zoom, y * zoom) for x, y in points]
        if width:
            for w, clr in ((width + 3, DARK + (235,)), (width, WHITE + (255,))):
                d.line(s, fill=clr, width=int(w * zoom))
                for x, y in s:
                    r = w * zoom / 2
                    d.ellipse([x - r, y - r, x + r, y + r], fill=clr)
        else:
            d.polygon(s, fill=WHITE + (255,))
            d.line(s + s[:2], fill=DARK + (235,), width=int(1.6 * zoom), joint="curve")

    def cell(draw):
        im = Image.new("RGBA", (size * zoom, size * zoom))
        draw(ImageDraw.Draw(im))
        return im.convert("RGBa").resize((size, size), Image.BOX).convert("RGBA")

    def crosshair(d):
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            edge(d, [(25 + 5 * dx, 25 + 5 * dy), (25 + 12 * dx, 25 + 12 * dy)], 2)
        edge(d, [(25, 25), (25, 25)], 1.5)

    def scroll(dx, dy):
        # chevron at the border of the cell, pointing outwards
        n = math.hypot(dx, dy)
        x, y = dx / n, dy / n
        tip = (25 + 21 * dx, 25 + 21 * dy)
        return lambda d: edge(d, [(tip[0] - 9 * x - 9 * y, tip[1] - 9 * y + 9 * x), tip, (tip[0] - 9 * x + 9 * y, tip[1] - 9 * y - 9 * x)], 4)

    def into(d):
        edge(d, [(17, 32), (17, 41), (35, 41), (35, 32)], 2)
        edge(d, [(26, 10), (26, 32)], 2.4)
        edge(d, [(19, 25), (26, 33), (33, 25)], 2.4)

    pointer = [(25, 25), (25, 44), (29.4, 40.2), (32.4, 47), (35.6, 45.6), (32.6, 39), (38.4, 38.6)]
    cells = [cell(lambda d: edge(d, pointer)), cell(crosshair), None]
    cells += [cell(scroll(dx, dy)) for dx, dy in ((0, -1), (0, 1), (-1, 0), (1, 0), (-1, -1), (1, -1), (-1, 1), (1, 1))]
    cells += [cell(lambda d: (edge(d, [(18, 18), (32, 32)], 3), edge(d, [(32, 18), (18, 32)], 3))), cell(into)]
    grip = render(tinted(hand, WHITE), size, box=(9, 9, 32), shadow=1)
    im = Image.new("RGBA", (size * 13, size))
    for i, part in enumerate(cells):
        im.paste(part or grip, (i * size, 0))
    return im


def define_objects():
    icons = "Objects.ocd/Icons.ocd/"
    for name, symbol in {
            "Arrow.ocd/GraphicsUp": arrow_to(0, -1), "Arrow.ocd/GraphicsDown": arrow_to(0, 1), "Arrow.ocd/GraphicsLeft": arrow_to(-1, 0),
            "Arrow.ocd/GraphicsRight": arrow_to(1, 0), "Bubbles.ocd/Graphics": bubbles, "Buy.ocd/Graphics": buy, "Sell.ocd/Graphics": sell,
            "Enter.ocd/Graphics": tinted(join, WHITE, arrow=GREEN), "Exit.ocd/Graphics": tinted(leave, WHITE, arrow=RED),
            "Grab.ocd/Graphics": grab, "Hand.ocd/Graphics": hand, "LetGo.ocd/Graphics": let_go,
            "Lightbulb.ocd/Graphics": bulb, "Lightbulb.ocd/GraphicsGreen": tinted(bulb, GREEN, on=True),
            "Lightbulb.ocd/GraphicsRed": tinted(bulb, RED, on=True), "Lightbulb.ocd/GraphicsYellow": tinted(bulb, GOLD, on=True),
            "Skull.ocd/Graphics": skull, "Star.ocd/Graphics": tinted(star, DIM), "Star.ocd/GraphicsBronze": tinted(star, BRONZE, alpha=.5),
            "Star.ocd/GraphicsSilver": tinted(star, SILVER, alpha=.5), "Star.ocd/GraphicsGold": tinted(star, GOLD, alpha=.5),
            "Swap.ocd/Graphics": repeat, "World.ocd/Graphics": network, "Wealth.ocd/Graphics": tinted(money, GOLD, amount=1),
            **{f"Wealth.ocd/Graphics{i}": tinted(money, GOLD, amount=i + 1) for i in range(5)}}.items():
        picture_file(f"{icons}{name}.2.png", symbol, 128)
    for name, symbol in {"Cancel.ocd/Graphics": cross, "Coins.ocd/Graphics": coins, "Ok.ocd/Graphics": check, "Ok.ocd/GraphicsMulti": checks,
                         "Ok.ocd/GraphicsRed": tinted(check, RED), "Play.ocd/Graphics": tinted(play, GREEN), "Stop.ocd/Graphics": tinted(pause, GOLD)}.items():
        picture_file(f"{icons}{name}.4.png", symbol, 128)
    for name, symbol in {"Fire.ocd/Graphics": flame, "Heart.ocd/Graphics": heart, "Heart.ocd/GraphicsBroken": broken_heart,
                         "Heart.ocd/GraphicsOnFire": badge(heart, "flame"), "Menu.ocd/ExtraSlot.ocd/Graphics": badge(chest, "plus"),
                         "Menu.ocd/Settings.ocd/Graphics": settings, "Menu.ocd/ChangeColor.ocd/Graphics": palette,
                         "Menu.ocd/ChangeColor.ocd/GraphicsGrey": tinted(palette, DIM), "Menu.ocd/ChangeBackground.ocd/Graphics": contrast,
                         "Menu.ocd/HideText.ocd/Graphics": tinted(letters, WHITE, hidden=True), "Menu.ocd/HideText.ocd/GraphicsShow": letters}.items():
        picture_file(f"{icons}{name}.png", symbol, 128)
    for name, direction in (("Graphics", 1), ("GraphicsLeft", -1)):
        picture_file(f"{icons}MoveItems.ocd/{name}.png", tinted(move_items, WHITE, direction=direction), 256, 128, (0, -64, 256))
    for name, text, clr in [(str(i), str(i), WHITE) for i in range(10)] + [
            ("Hash", "#", WHITE), ("Inf", "∞", WHITE), ("Minus", "−", WHITE), ("Plus", "+", WHITE), ("PlusGreen", "+", GREEN), ("Sum", "Σ", WHITE)]:
        picture_file(f"{icons}Number.ocd/Graphics{name}.2.png", number(text, clr), 128, shadow=.8)
    for name, text in [(str(i), str(i)) for i in range(10)] + [("10", "×")]:
        picture_file(f"{icons}SlimNumber.ocd/Graphics{name}.2.png", number(text, bold=False, height=.4 / .92, max_width=.9), 64, 128, (-32, 0, 128))
    for i in range(24):
        picture_file(f"{icons}Rank.ocd/Graphics{i}.4.png", rank(i), 64)
    for i in range(1, 5):
        picture_file(f"{icons}Rank.ocd/GraphicsUpgrade{i}.4.png", rank(23 + i), 64)

    # Goals and rules: no parchment, the menus and the HUD bring their own surface
    goals, rules = "Objects.ocd/Goals.ocd/", "Objects.ocd/Rules.ocd/"
    airplane = lambda c: plane(c, WHITE)
    protect = lambda s: lambda c: (shield(c), s(c.sub(.27, .23, .46, .15)))
    for name, symbol in {
            goals + "CaptureTheFlag": tinted(flag, WHITE), goals + "Construction": hammer, goals + "DeathMatch": skull, goals + "Defense": protect(home),
            goals + "Expansion": lambda c: (expand(c), flag(c.sub(.36, .34, .32, .2), ACCENT)), goals + "KingOfTheHill": hill_star,
            goals + "LastManStanding": badge(person, "star"), goals + "Melee": swords, goals + "MultiRoundMelee": badge(swords, "repeat"),
            goals + "Parkour": finish_flag, goals + "Resource": pickaxe, goals + "RubyHunt": tinted(gem, RED), goals + "ScriptGoal": braces,
            goals + "SellGems": badge(gem, "coin", clr=VIOLET), goals + "Wealth": coins,
            "Defense.ocf/FightForGidl.ocs/ProtectTheStatue": protect(tinted(star, GOLD, alpha=.5)), "Defense.ocf/Windmill.ocs/SaveTheWindmills": pinwheel,
            "Arena.ocf/IAmRich.ocs/BeRich": coins, "Missions.ocf/AcidDrilling.ocs/AcidDrilling": badge(drop, "down", clr=GREEN),
            "Missions.ocf/Crash.ocs/PlaneGoal": airplane, "Missions.ocf/Skylands.ocs/PlaneGoal": airplane,
            "Missions.ocf/DarkCastle.ocs/AssassinationGoal": tinted(sword, RED), "Missions.ocf/DeadlyGrotto.ocs/RepairStatue": wrench,
            "Missions.ocf/DeepSeaMining.ocs/GoalCrystalCommunicator": crystals, "Missions.ocf/MineRescue.ocs/ElevatorEnergy": bolt,
            "Missions.ocf/MtBrame.ocs/GoalGetBack": home, "Tutorials.ocf/Tutorial.ocd/TutorialGoal": learn,
            "Worlds.ocf/Chine.ocs/GoalIcon": cannon, "Worlds.ocf/Clonkomotive.ocs/LocomotiveGoal": locomotive,
            "Worlds.ocf/HorridHighway.ocs/LocomotiveHighway": locomotive,
            "Objects.ocd/HUD.ocd/Controller.ocd/ControllerGoal": goal_tile}.items():
        picture_file(f"{name}.ocd/Graphics.2.png", symbol, 128)
    for name, symbol in {rules + "BuyAtFlagpole": badge(flag, "coin"), rules + "Gravestones": tombstone, rules + "Killlogs": badge(notes, "alert"),
                         rules + "NoEnergy": tinted(crossed_bolt, GOLD), rules + "ObjectFade": badge(cube, "clock"), rules + "TeamAccount": badge(group, "coin")}.items():
        picture_file(f"{name}.ocd/Graphics.4.png", symbol, 128)
    for name, symbol in {rules + "FastPump": fast_pump, rules + "NoFriendlyFire": crossed(swords, WHITE, RED),
                         rules + "Relaunch": badge(person, "repeat"), "Objects.ocd/Environment.ocd/Time": sun_clock}.items():
        picture_file(f"{name}.ocd/Graphics.4.png", symbol, 128)
    for name, symbol in {"Experimental.ocd/Ambience": music, "Worlds.ocf/RapidRefining.ocs/RefineryGoal": drops}.items():
        picture_file(f"{name}.ocd/Graphics.png", symbol, 128)
    for i in range(1, 4):
        picture_file(f"Worlds.ocf/Krakatoa.ocs/GoalIcon.ocd/Graphics{i}.2.png", upgrade(plane, i, GOLD), 128)
    raid = "Missions.ocf/Raid.ocs/Goal.ocd/Graphics"
    for name, symbol in {raid: axe, raid + "Newton": badge(person, "alert"), raid + "Pyrit": badge(person, "alert", clr=RED), raid + "Plane": airplane,
                         "Missions.ocf/TreasureHunt.ocs/TreasureHunt.ocd/Graphics": airplane, "Missions.ocf/TreasureHunt.ocs/TreasureHunt.ocd/GraphicsHunt": chest}.items():
        picture_file(f"{name}.2.png", symbol, 128)

    # Scoreboard, upgrades and signs above things in the game
    lib = "Objects.ocd/Libraries.ocd/"
    for name, symbol in {"Death": skull, "Kill": sword, "KillStreak": badge(sword, "flame"), "Relaunch": repeat}.items():
        picture_file(f"{lib}Scoreboard.ocd/{name}.ocd/Graphics.4.png", symbol, 128)
    picture_file(rules + "Relaunch.ocd/RelaunchContainer.ocd/Graphics.png", protect(tinted(repeat, ACCENT)), 92)
    for i in range(1, 4):
        home_icon = "Defense.ocf/Defense.ocd/Homebase.ocd/Icon.ocd/Graphics"
        picture_file(f"{home_icon}Life{i}.2.png", upgrade(heart, i, GREEN), 128)
        picture_file(f"{home_icon}LoadSpeed{i}.2.png", upgrade(bow, i, GOLD), 128)
        picture_file(f"{home_icon}ShootingStrength{i}.2.png", upgrade(swords, i, RED), 128)
    power = lib + "Structures.ocd/Power.ocd/"
    picture_file(power + "Producer.ocd/Graphics.3.png", tinted(bolt, GREEN, alpha=.7), 39, 57, (-9, 0, 57))
    picture_file(power + "Consumer.ocd/Graphics.3.png", tinted(bolt, RED, alpha=.7), 39, 57, (-9, 0, 57))
    previewer = lib + "Constructor.ocd/ConstructionPreviewer.ocd/"
    picture_file(previewer + "IconCombine.ocd/Graphics.3.png", combine, 69, 45)
    picture_file(previewer + "IconFlip.ocd/Graphics.8.png", flip, 192, 104)
    # these are colored by scripts and therefore white
    for name in (goals + "Parkour.ocd/Arrow.ocd", lib + "Structures.ocd/Flag.ocd/ConstructionPreviewer.ocd/Arrow.ocd"):
        picture_file(name + "/Graphics.8.png", tinted(arrow_to(0, -1), WHITE, w=.16), 128, 288, (4, 2, 120))
    picture_file(lib + "Structures.ocd/Flag.ocd/Marker.ocd/Graphics.8.png", lambda c: c.shape(((.08, .1), (.92, .1), (.5, .92)), WHITE, .5), 64)
    picture_file(goals + "KingOfTheHill.ocd/KingOfTheHillLocation.ocd/KingOfTheHillStar.ocd/Graphics.4.png",
                 lambda c: c.shape(star_points(.5, .5, .46, .5, 6), WHITE, .55), 64)
    picture_file(goals + "Parkour.ocd/CheckPoint.ocd/Flag.ocd/Graphics.2.png", tinted(flag, WHITE, fill=DIM), 128)
    picture_file(goals + "Parkour.ocd/CheckPoint.ocd/Flag.ocd/GraphicsStart.2.png", badge(person, "check"), 128)
    picture_file(lib + "ClonkControl.ocd/Crosshair.ocd/Graphics.4.png", crosshair, 140, shadow=.8)
    pipe = "Objects.ocd/Items.ocd/Tools.ocd/Pipe.ocd/Graphics"
    for name, symbol in {"Drain": tinted(arrow_to(0, 1), RED, w=.18), "Source": tinted(arrow_to(0, -1), GREEN, w=.18), "Air": bubbles}.items():
        picture_file(f"{pipe}{name}.png", symbol, 128, 64, (64, 1, 30))
    cars = "Experimental.ocf/CableLorrys.ocs/CableCars.ocd/"
    engage = lambda s, clr: lambda c: (c.line((.2, .5 + .3 * s), (.8, .5 - .3 * s), clr=clr, w=.11),
                                       c.line((.5 - .1 * s, .5 - .3 * s), (.5 + .3 * s, .5 - .3 * s), (.5 + .3 * s, .5 + .1 * s), clr=clr, w=.11))
    for name, symbol in {"": tinted(play, GOLD), "Grey": tinted(play, DIM), "Left": mirrored(play, GOLD), "LeftGrey": mirrored(play, DIM),
                         "Engage": engage(1, GREEN), "Disengage": lambda c: (c.line((.8, .2), (.2, .8), clr=RED, w=.11), c.line((.2, .4), (.2, .8), (.6, .8), clr=RED, w=.11))}.items():
        picture_file(f"{cars}Libraries.ocd/CableCar.ocd/Icons.ocd/Graphics{name}.4.png", symbol, 128)
    picture_file(cars + "Structures.ocd/Crossing.ocd/Icons.ocd/GraphicsDropOff.2.png", tinted(update, WHITE), 128)
    picture_file(cars + "Structures.ocd/Crossing.ocd/Icons.ocd/GraphicsStation.2.png", cable_car, 128)

    add("Objects.ocd/Helpers.ocd/Dialogue.ocd/Graphics.6.png", attention_marks)

    # Helpers in the editor
    helpers = "Objects.ocd/Helpers.ocd/"
    picture_file(helpers + "Clock.ocd/Graphics.2.png", clock, 128)
    picture_file(helpers + "Sequence.ocd/Graphics.4.png", tinted(film, DIM), 64)
    picture_file(helpers + "Sequence.ocd/GraphicsActive.4.png", tinted(film, GOLD), 64)
    picture_file(helpers + "EnemySpawn.ocd/Graphics.4.png", tinted(skull, RED), 64)
    picture_file("Objects.ocd/Environment.ocd/Ambience.ocd/AmbienceSound.ocd/Graphics.4.png", music, 64)


def mirrored(symbol, clr):
    def draw(c):
        part = Canvas(1)
        part.im, part.ox, part.oy, part.s = Image.new("RGBA", c.im.size), c.ox, c.oy, c.s
        symbol(part, clr)
        c.im.alpha_composite(part.im.transpose(Image.FLIP_LEFT_RIGHT))
    return draw


def buy(c):
    coin(c.sub(.44, 0, .56, .13))
    c.line((.62, .5), (.14, .9), clr=GREEN, w=.1)
    c.line((.14, .6), (.14, .9), (.46, .9), clr=GREEN, w=.1)


def sell(c):
    coin(c.sub(.44, .44, .56, .13))
    c.line((.08, .1), (.46, .46), clr=RED, w=.1)
    c.line((.46, .16), (.46, .46), (.16, .46), clr=RED, w=.1)


def move_items(c, clr=WHITE, direction=1):
    x = (lambda v: v) if direction > 0 else (lambda v: 1 - v)
    c.line((x(.06), .5), (x(.92), .5), clr=clr, w=.055)
    c.line((x(.8), .38), (x(.93), .5), (x(.8), .62), clr=clr, w=.055)
    for v in (.2, .37, .54):
        c.dot(x(v), .38, .035, clr)


def goal_tile(c):
    c.fill(rounded(.02, .02, .98, .98, .2), WHITE, .14)
    c.line(*rounded(.02, .02, .98, .98, .2), clr=WHITE, close=True, w=.02)


def attention_marks():
    """Blinking sign above somebody who wants to talk"""
    im = Image.new("RGBA", (192, 144))
    for i in range(4):
        clr = tuple(round(g + (v - g) * i / 3) for g, v in zip(GOLD, WHITE))
        mark = lambda c, clr=clr: (c.line((.5, .16), (.5, .6), clr=clr, w=.15), c.dot(.5, .84, .09, clr))
        im.paste(render(mark, 48, 144, (-48, 0, 144), shadow=.8), (48 * i, 0))
    return im


def crossed_bolt(c, clr=GOLD):
    bolt(c, clr)
    c.line((.1, .1), (.9, .9), w=.2, erase=True)
    c.line((.1, .1), (.9, .9), clr=RED)


def fast_pump(c):
    drop(c.sub(-.06, .1, .8), ACCENT)
    for x in (.62, .8):
        c.line((x, .3), (x + .16, .5), (x, .7), clr=GREEN)


def sun_clock(c):
    clock(c.sub(.2, .2, .6, .13))
    for i in range(8):
        a = PI / 4 * i
        c.line((.5 + .36 * math.cos(a), .5 + .36 * math.sin(a)), (.5 + .46 * math.cos(a), .5 + .46 * math.sin(a)), clr=GOLD)


def combine(c):
    for x in (.0, .4):
        c.arc(.3 + x, .5, .26, clr=GOLD)


def crosshair(c):
    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        c.line((.5 + .12 * dx, .5 + .12 * dy), (.5 + .34 * dx, .5 + .34 * dy), clr=RED, w=.05)
    c.dot(.5, .5, .025, RED)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--check", action="store_true", help="write nothing, list the files that differ")
    parser.add_argument("--preview", type=Path, help="write an overview of all pictures")
    parser.add_argument("--only", default="", help="only files whose path contains this text")
    args = parser.parse_args()
    define_sheets()
    define_objects()
    changed, pictures = [], []
    for file, make in OUTPUT.items():
        if args.only not in str(file):
            continue
        im = make()
        pictures.append((file, im))
        old = Image.open(file).convert("RGBA") if file.exists() else None
        if old is None or old.size != im.size or old.tobytes() != im.tobytes():
            changed.append(file)
            if not args.check:
                im.save(file)
                # definitions have one version of each picture: remove that of another resolution
                if file.parent != GFX:
                    stem = file.name.split(".")[0]
                    for other in file.parent.glob(stem + ".*png"):
                        if other != file and other.name.split(".")[0] == stem:
                            other.unlink()
    for file in changed:
        print(file.relative_to(ROOT))
    if args.preview:
        cell, columns = 132, 14
        single = [(f, i) for f, i in pictures if f.parent != GFX]
        over = Image.new("RGB", (cell * columns, (cell + 14) * math.ceil(len(single) / columns)), (52, 74, 110))
        d = ImageDraw.Draw(over)
        for i, (file, im) in enumerate(single):
            im = im.copy()
            im.thumbnail((cell - 12, cell - 12))
            x, y = i % columns * cell, i // columns * (cell + 14)
            over.paste(im, (x + 6, y + 4), im)
            d.text((x + 4, y + cell - 4), f"{file.parent.name[:-4]} {file.name.split('.')[0][8:]}"[:22], fill="white")
        over.save(args.preview)
    return 1 if args.check and changed else 0


if __name__ == "__main__":
    sys.exit(main())
