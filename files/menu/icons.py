#!/usr/bin/env python3
"""Draws the small pictures for the buttons on the rows of a menu (files/vfs/mt/menu). White, because the game colors them.

Usage: icons.py <output folder>
"""
import sys

from PIL import Image, ImageDraw

SIZE = 64       # the size of the drawings below
PIXELS = 40     # twice the size on the screen
SCALE = 16      # drawn bigger, for smooth edges


def bezier(points, steps=40):
    result = []
    for i in range(steps + 1):
        t = i / steps
        line = points
        while len(line) > 1:
            line = [((1 - t) * a[0] + t * b[0], (1 - t) * a[1] + t * b[1]) for a, b in zip(line, line[1:])]
        result.append(line[0])
    return result


def scaled(points):
    return [(x * SCALE, y * SCALE) for x, y in points]


def stroke(draw, points, start, end, color=255):
    """A line that goes from one width to another."""
    for i, (x, y) in enumerate(points):
        radius = (start + (end - start) * i / (len(points) - 1)) / 2
        draw.ellipse(scaled([(x - radius, y - radius), (x + radius, y + radius)])[0]
                     + scaled([(x - radius, y - radius), (x + radius, y + radius)])[1], fill=color)


def quill(draw):
    # The feather leans to the right, with its point at the bottom left
    left = bezier([(20, 44), (16, 22), (34, 8), (60, 4)])
    right = bezier([(60, 4), (60, 24), (50, 42), (24, 47)])
    draw.polygon(scaled(left + right), fill=255)
    # Two gaps between the barbs
    draw.polygon(scaled([(56, 27), (41, 29), (52, 34)]), fill=0)
    draw.polygon(scaled([(20, 20), (32, 27), (16, 28)]), fill=0)
    # The shaft shows as a line in the feather and goes on below it, down to the nib
    shaft = bezier([(52, 11), (36, 22), (24, 38), (17, 50)], 300)
    stroke(draw, shaft, 1.5, 4.5, 0)
    stroke(draw, bezier([(24, 40), (19, 47), (13, 54), (6, 61)], 300), 5.5, 2)


def cross(draw):
    for a, b in (((13, 13), (51, 51)), ((51, 13), (13, 51))):
        middle = (32, 32)
        stroke(draw, bezier([a, middle], 200), 6, 9)
        stroke(draw, bezier([middle, b], 200), 9, 6)


for name, paint in (("quill", quill), ("cross", cross)):
    mask = Image.new("L", (SIZE * SCALE, SIZE * SCALE), 0)
    paint(ImageDraw.Draw(mask))
    image = Image.new("RGBA", (PIXELS, PIXELS), (255, 255, 255, 0))
    image.putalpha(mask.resize((PIXELS, PIXELS), Image.LANCZOS))
    image.save("{}/{}.png".format(sys.argv[1], name))
