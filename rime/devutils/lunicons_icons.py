#!/usr/bin/env python3
# Converts Lunicons icons (https://lunicons.app, a licensed pack) to the icons
# Rime draws, using Zen's Nucleo icon (https://nucleoapp.com, also licensed)
# instead wherever nucleo_icons.py maps one (see nucleo_outline()):
# - aside_icons.cc (toolbar and location bar) and tab_row_icons.cc (the tab
#   row's New Tab and close buttons) and pinned_tile_icons.cc (a pinned
#   tile's Back to pinned page and Move to a new tab), Rime's own icons;
# - a .icon file for each Chromium icon fluent_icons.py used to replace (its
#   ICON_FILES), so the browser's native UI draws one icon set; the window's
#   caption buttons stay Segoe Fluent, as Windows draws them;
# - rime_window_icons.ts, the settings window's icons.
#
# Style, following Rime's icon rules:
# - Outline only, by the user's choice: no solid icons, not even for an "on"
#   state. kStarFilledIcon and kBookmarkFilledIcon are outline too; the
#   bookmarked ribbon shows its state in the accent color.
# - Each icon's 24-unit grid is scaled to `size` DIPs and centered in its
#   canvas, the box its Segoe Fluent glyph had, so icons keep their place. The
#   size is a step larger than the glyph's, to match the size of Zen's.
# - Rendered as Zen's icons are: 1.33 DIP strokes with each one's outer edge
#   on a pixel boundary (see STROKE). An earlier version fitted 1 DIP strokes
#   to whole pixels, which looked noisy.
# - Strokes become filled outlines with round caps and joins, as the SVGs draw
#   them. Chromium's own STROKE always draws sharp (miter) joins.
#
# The raw SVGs are licensed for this project but must not be redistributed as
# files, so they stay out of git, in build/lunicons and build/nucleo. Only the
# converted icons are committed. Fetching Lunicons needs the license key in
# LUNICONS_KEY; nucleo_icons.py copies the Nucleo ones from a Zen checkout.
#
# Usage:
#   python -P nucleo_icons.py                 # copies the Nucleo SVGs Rime uses
#   python -P lunicons_icons.py --fetch       # downloads the Lunicons SVGs
#   python -P lunicons_icons.py [--out build/src]  # checks them, writes the icons
# Every run writes build/lunicons/preview.png and preview-files.png; look at
# them before building. It
# refuses to write icons at a size outside the set (see check()).
# Needs skia-python (pip install skia-python==144.1) and, for --fetch, Node.js.

import argparse
import math
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

import skia

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nucleo_icons import LUNICONS_TO_NUCLEO, OUT_DIR as NUCLEO_DIR

ROOT = Path(__file__).resolve().parents[2]
SVG_DIR = ROOT / 'build' / 'lunicons'
VIEWS = ROOT / 'rime' / 'chromium' / 'chrome' / 'browser' / 'ui' / 'views' / 'rime'
CLI = 'lunicons-cli@0.1.0'

# (icon name, Lunicons icon, style, size, canvas). Sizes in DIPs: the grid is
# drawn at 18 DIPs on 20 DIP toolbar buttons and in 18 DIP location bar icons,
# so round shapes like Reload's circle come out the 14 pixels across that
# Zen's do; smaller circles have too few pixels to look round. Search and Add are a step
# smaller, as they were.
ASIDE_ICONS = [
    ('kBackIcon', 'chevron-left', 'outline', 18, 20),
    ('kForwardIcon', 'chevron-right', 'outline', 18, 20),
    ('kReloadIcon', 'refresh', 'outline', 18, 20),
    ('kStopIcon', 'x', 'outline', 18, 20),
    ('kSearchIcon', 'search', 'outline', 16, 20),
    ('kSidebarLeftIcon', 'sidebar', 'outline', 18, 20),
    ('kSidebarRightIcon', 'sidebar-right', 'outline', 18, 20),
    ('kMenuIcon', 'more-horizontal', 'outline', 18, 20),
    ('kAddIcon', 'plus', 'outline', 16, 20),
    ('kExtensionsIcon', 'widget', 'outline', 18, 20),
    ('kStarIcon', 'star', 'outline', 18, 18),
    ('kStarFilledIcon', 'star', 'outline', 18, 18),
    ('kLinkIcon', 'link', 'outline', 18, 18),
    ('kBookmarkIcon', 'bookmark', 'outline', 18, 18),
    ('kBookmarkFilledIcon', 'bookmark', 'outline', 18, 18),
]

# The tab row's icons. kTabRowAddIcon is drawn at its own 16 DIPs, with the
# grid at 18 like the toolbar's. kTabCloseIcon
# is drawn at its button's size, so it keeps the old cross's proportions: a
# cross 5/24 of the canvas across (Lunicons' x at 10 of 24), and a stroke of
# 1/24 of the canvas.
TAB_ROW_ICONS = [
    ('kTabRowAddIcon', 'plus', 'outline', 18, 16, None),
    ('kTabCloseIcon', 'x', 'outline', 10, 24, 1.0),
]

# The icons a pinned tile's favicon turns into while hovered, once the tile
# has left its pinned URL: Back to pinned page, and with Ctrl held, Move to a
# new tab. Drawn in the favicon's 16 DIP box, filling it as the favicon does.
PINNED_TILE_ICONS = [
    ('kPinnedReturnIcon', 'undo', 'outline', 16, 16),
    ('kPinnedSeparateIcon', 'external-link', 'outline', 16, 16),
]

# How icons are rendered, as Zen's are: strokes are STROKE DIPs, about what
# Zen's Nucleo icons come to at 16px and Lunicons' own weight (2 of 24 at 16),
# and with FIT_PIXELS each stroke's outer edge sits on a pixel boundary, so it
# lights one full pixel outside and a third of one inside (see fit_axis()).
# Zen's icons land that way; left unfitted the same strokes split evenly over
# two pixels and look soft. An earlier version fitted 1 DIP strokes to whole
# pixels instead, which made straight lines crisp but curves dim, so icons
# looked noisy.
STROKE = 4 / 3
FIT_PIXELS = True

GRID = 24

# Shapes narrower than this, in grid units (3 DIPs at 16), aren't fitted.
MIN_FIT_SPAN = 4.5

# Stroke ends this close to another stroke's corner or end, in DIPs, are joined
# to it (see join_near_ends()).
JOIN_DISTANCE = 0.75

# The sizes icons drawn at their canvas size may have, in DIPs: the toolbar's,
# and a step smaller for Search and Add (see check()).
ICON_SIZES = (18, 16)

# How much heavier curves and diagonals are drawn than straight lines, in
# fitted icons (see icon_outline()).
CURVE_WEIGHT = 1.35

# Curves and diagonals shorter than this, in DIPs, keep the straight lines'
# weight.
MIN_CURVE_LENGTH = 3
# Icons made only of dots, drawn as round dots DOT_DIAMETER grid units across
# (Lunicons' own size: a radius 1 circle under its 2 unit stroke).
DOT_ICONS = {'more-horizontal', 'more-vertical'}
DOT_DIAMETER = 4

HEADER = """\
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.
//
// The icon shapes are Lunicons (https://lunicons.app) and Nucleo
// (https://nucleoapp.com), used under their licenses, not the GPL. See
// rime/README.md.

// Generated by rime/devutils/lunicons_icons.py. Do not edit by hand.

#include "chrome/browser/ui/views/rime/{header}"

#include "components/vector_icons/cc_macros.h"
#include "ui/gfx/vector_icon_types.h"

#define DECLARE_VECTOR_COMMAND(x) using gfx::x;
DECLARE_VECTOR_COMMANDS

namespace rime {{
"""


def all_icons():
    """(Lunicons icon, style) for every icon Rime uses, Nucleo ones included."""
    icons = {(icon, style) for _, icon, style, *_ in ASIDE_ICONS + TAB_ROW_ICONS + PINNED_TILE_ICONS}
    icons |= {(icon, style) for _, icon, style, *_ in icon_file_entries()}
    icons |= {(icon, 'outline') for icon in SETTINGS_WINDOW_ICONS.values()}
    return icons


def fetch():
    if not os.environ.get('LUNICONS_KEY'):
        sys.exit('error: set LUNICONS_KEY to your Lunicons license key')
    SVG_DIR.mkdir(parents=True, exist_ok=True)
    for style in ('outline', 'solid'):
        names = sorted(icon for icon, s in all_icons()
                       if s == style and icon not in LUNICONS_TO_NUCLEO)
        if not names:
            continue
        # The CLI writes inside its working folder only, so it runs in
        # build/lunicons. The stroke width is irrelevant: strokes are redone here.
        subprocess.run(['npx', '-y', CLI, 'add', *names, '--format', 'svg', '--style',
                        style, '--dir', style, '--force'],
                       cwd=SVG_DIR, check=True, shell=(os.name == 'nt'))


# --- SVG to Skia paths -------------------------------------------------------

_TOKEN = re.compile(r'[A-Za-z]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?')
_ARGS = {'M': 2, 'L': 2, 'H': 1, 'V': 1, 'C': 6, 'S': 4, 'Q': 4, 'T': 2, 'A': 7, 'Z': 0}


def parse_path(d):
    """An SVG path's d attribute as a skia.Path."""
    path = skia.Path()
    tokens = _TOKEN.findall(d)
    i = 0
    cmd = None
    x = y = sx = sy = 0.0
    last_ctrl = None
    while i < len(tokens):
        if tokens[i].isalpha():
            cmd = tokens[i]
            i += 1
            if cmd in 'Zz':
                path.close()
                x, y = sx, sy
                last_ctrl = None
                continue
        upper = cmd.upper()
        n = _ARGS[upper]
        args = [float(t) for t in tokens[i:i + n]]
        i += n
        rel = cmd.islower()
        ox, oy = (x, y) if rel else (0.0, 0.0)
        if upper == 'M':
            x, y = args[0] + ox, args[1] + oy
            path.moveTo(x, y)
            sx, sy = x, y
            cmd = 'l' if rel else 'L'  # Further pairs are line-tos.
            last_ctrl = None
        elif upper == 'L':
            x, y = args[0] + ox, args[1] + oy
            path.lineTo(x, y)
            last_ctrl = None
        elif upper == 'H':
            x = args[0] + (x if rel else 0)
            path.lineTo(x, y)
            last_ctrl = None
        elif upper == 'V':
            y = args[0] + (y if rel else 0)
            path.lineTo(x, y)
            last_ctrl = None
        elif upper == 'C':
            x1, y1, x2, y2, x, y = (args[0] + ox, args[1] + oy, args[2] + ox,
                                    args[3] + oy, args[4] + ox, args[5] + oy)
            path.cubicTo(x1, y1, x2, y2, x, y)
            last_ctrl = ('C', x2, y2)
        elif upper == 'S':
            x1, y1 = ((2 * x - last_ctrl[1], 2 * y - last_ctrl[2])
                      if last_ctrl and last_ctrl[0] == 'C' else (x, y))
            x2, y2, x, y = args[0] + ox, args[1] + oy, args[2] + ox, args[3] + oy
            path.cubicTo(x1, y1, x2, y2, x, y)
            last_ctrl = ('C', x2, y2)
        elif upper == 'Q':
            x1, y1, x, y = args[0] + ox, args[1] + oy, args[2] + ox, args[3] + oy
            path.quadTo(x1, y1, x, y)
            last_ctrl = ('Q', x1, y1)
        elif upper == 'T':
            x1, y1 = ((2 * x - last_ctrl[1], 2 * y - last_ctrl[2])
                      if last_ctrl and last_ctrl[0] == 'Q' else (x, y))
            x, y = args[0] + ox, args[1] + oy
            path.quadTo(x1, y1, x, y)
            last_ctrl = ('Q', x1, y1)
        elif upper == 'A':
            rx, ry, rot, large, sweep = args[:5]
            x, y = args[5] + ox, args[6] + oy
            path.arcTo(rx, ry, rot,
                       skia.Path.ArcSize.kLarge_ArcSize if large else
                       skia.Path.ArcSize.kSmall_ArcSize,
                       skia.PathDirection.kCW if sweep else skia.PathDirection.kCCW,
                       x, y)
            last_ctrl = None
    return path


def element_path(el):
    tag = el.tag.split('}')[-1]
    a = el.attrib
    num = lambda k, default=0.0: float(a.get(k, default))
    path = skia.Path()
    if tag == 'path':
        return parse_path(a['d'])
    if tag == 'circle':
        path.addCircle(num('cx'), num('cy'), num('r'))
    elif tag == 'ellipse':
        path.addOval(skia.Rect.MakeXYWH(num('cx') - num('rx'), num('cy') - num('ry'),
                                        2 * num('rx'), 2 * num('ry')))
    elif tag == 'rect':
        rx = num('rx', a.get('ry', 0))
        ry = num('ry', a.get('rx', 0))
        path.addRRect(skia.RRect.MakeRectXY(
            skia.Rect.MakeXYWH(num('x'), num('y'), num('width'), num('height')), rx, ry))
    elif tag == 'line':
        path.moveTo(num('x1'), num('y1'))
        path.lineTo(num('x2'), num('y2'))
    elif tag in ('polyline', 'polygon'):
        pts = [float(v) for v in re.split(r'[\s,]+', a['points'].strip())]
        path.moveTo(pts[0], pts[1])
        for px, py in zip(pts[2::2], pts[3::2]):
            path.lineTo(px, py)
        if tag == 'polygon':
            path.close()
    else:
        return None
    return path


def icon_shapes(icon, style):
    """The icon's shapes in its 24-unit grid, and whether they are strokes."""
    root = ET.parse(SVG_DIR / style / f'{icon}.svg').getroot()
    if root.get('viewBox', '0 0 24 24').split() != ['0', '0', '24', '24']:
        sys.exit(f'error: {icon}.svg is not on a 24-unit grid')
    stroked = root.get('stroke', 'none') != 'none'
    shapes = [p for p in (element_path(el) for el in root.iter()) if p is not None]
    return shapes, stroked


def path_points(path):
    """Every point of a path, with the verb it belongs to."""
    it = skia.Path.Iter(path, False)
    while True:
        verb, pts = it.next()
        if verb == skia.Path.Verb.kDone_Verb:
            return
        yield verb, pts, it


def straight_edges(shapes):
    """The x of every vertical line and the y of every horizontal one."""
    xs, ys = set(), set()
    for path in shapes:
        for verb, pts, _ in path_points(path):
            if verb != skia.Path.Verb.kLine_Verb:
                continue
            (x0, y0), (x1, y1) = (pts[0].x(), pts[0].y()), (pts[1].x(), pts[1].y())
            if abs(x0 - x1) < 1e-6 and abs(y0 - y1) > 1e-6:
                xs.add(round(x0, 4))
            if abs(y0 - y1) < 1e-6 and abs(x0 - x1) > 1e-6:
                ys.add(round(y0, 4))
    return sorted(xs), sorted(ys)


def _curve_point(verb, pts, w, t):
    """A point on a quadratic, conic or cubic segment."""
    P = [(p.x(), p.y()) for p in pts]
    u = 1 - t
    if verb == skia.Path.Verb.kCubic_Verb:
        k = (u ** 3, 3 * u * u * t, 3 * u * t * t, t ** 3)
        return tuple(sum(k[i] * P[i][a] for i in range(4)) for a in (0, 1))
    k = (u * u, 2 * u * t * (w if verb == skia.Path.Verb.kConic_Verb else 1), t * t)
    d = sum(k)
    return tuple(sum(k[i] * P[i][a] for i in range(3)) / d for a in (0, 1))


def curve_extremes(shapes):
    """Where curves run straight up-down (their x) or left-right (their y):
    the sides of a circle, the outer edge of a rounded corner. Font hinting
    fits these as well as straight lines, or a round shape comes out half
    sharp and half blurred."""
    xs, ys = set(), set()
    curves = (skia.Path.Verb.kQuad_Verb, skia.Path.Verb.kConic_Verb,
              skia.Path.Verb.kCubic_Verb)
    for path in shapes:
        # Shapes this small (a dot) would only be squashed by fitting both
        # their sides; they're left to their own anti-aliasing.
        bounds = path.computeTightBounds()
        tiny = (bounds.width() < MIN_FIT_SPAN, bounds.height() < MIN_FIT_SPAN)
        for verb, pts, it in path_points(path):
            if verb not in curves:
                continue
            w = it.conicWeight() if verb == skia.Path.Verb.kConic_Verb else 1
            samples = [_curve_point(verb, pts, w, i / 64) for i in range(65)]
            for axis, out in ((0, xs), (1, ys)):
                if tiny[axis]:
                    continue
                vals = [pt[axis] for pt in samples]
                for i in range(1, 64):
                    if (vals[i] - vals[i - 1]) * (vals[i + 1] - vals[i]) < 0 or (
                            vals[i] == vals[i - 1] == vals[i + 1]):
                        out.add(round(vals[i], 3))
                # A curve ending where it runs straight (a rounded corner meeting
                # a side) has its extreme at an end.
                for i, j in ((0, 1), (64, 63)):
                    if abs(vals[i] - vals[j]) < 1e-4 * 64:
                        out.add(round(vals[i], 3))
    return sorted(xs), sorted(ys)


def fit_axis(edges, extremes, scale, offset, half, outer=None, center=None):
    """A map from grid units to canvas DIPs along one axis that puts each
    straight edge, then each curve extreme, on the pixel grid at 100%: on a
    pixel's center (`half`) for the center of a 1 DIP stroke, or on a pixel
    boundary for the edge of a fill. Coordinates within a pixel of one already
    fitted are left to follow it, so small details aren't pushed around.
    Points between fitted ones are interpolated, so curves keep their shape;
    points outside them move with the nearest one.

    With `outer` (half a stroke's width, for strokes that aren't a whole
    number of pixels), each stroke's outer edge, the side away from `center`,
    goes on a pixel boundary instead: a 1.33 DIP stroke then lights one full
    pixel on the outside and a third of one inside, which is how Zen's icons
    land."""
    linear = lambda c: c * scale + offset
    chosen = []
    for c in list(edges) + list(extremes):
        if all(abs(c - k) * scale >= 1 for k in chosen):
            chosen.append(c)
    anchors = []
    for c in sorted(chosen):
        x = linear(c)
        if outer is None:
            t = math.floor(x - half + 0.5) + half
        elif x < center:
            t = math.floor(x - outer + 0.5) + outer
        else:
            t = math.floor(x + outer + 0.5) - outer
        # Keep the map increasing: an edge never lands on or before the last.
        if anchors and t <= anchors[-1][1]:
            t = anchors[-1][1] + 1
        anchors.append((c, t))
    if not anchors:
        return linear

    def fit(c):
        if c <= anchors[0][0]:
            return anchors[0][1] + (c - anchors[0][0]) * scale
        if c >= anchors[-1][0]:
            return anchors[-1][1] + (c - anchors[-1][0]) * scale
        for (c0, t0), (c1, t1) in zip(anchors, anchors[1:]):
            if c0 <= c <= c1:
                return t0 + (c - c0) * (t1 - t0) / (c1 - c0)
    return fit


def warp(path, fx, fy):
    """`path` with each point moved by the axis maps."""
    out = skia.Path()
    for verb, pts, it in path_points(path):
        q = [(fx(p.x()), fy(p.y())) for p in pts]
        if verb == skia.Path.Verb.kMove_Verb:
            out.moveTo(*q[0])
        elif verb == skia.Path.Verb.kLine_Verb:
            out.lineTo(*q[1])
        elif verb == skia.Path.Verb.kQuad_Verb:
            out.quadTo(*q[1], *q[2])
        elif verb == skia.Path.Verb.kConic_Verb:
            out.conicTo(*q[1], *q[2], it.conicWeight())
        elif verb == skia.Path.Verb.kCubic_Verb:
            out.cubicTo(*q[1], *q[2], *q[3])
        elif verb == skia.Path.Verb.kClose_Verb:
            out.close()
    return out


def path_ends(path):
    """The first and last points of an open path, or None if it's closed."""
    points = [pt for verb, pts, _ in path_points(path) for pt in pts[1:]
              if verb != skia.Path.Verb.kClose_Verb]
    first = next((pts[0] for verb, pts, _ in path_points(path)
                  if verb == skia.Path.Verb.kMove_Verb), None)
    closed = any(verb == skia.Path.Verb.kClose_Verb for verb, _, _ in path_points(path))
    if closed or first is None or not points:
        return None
    return (first.x(), first.y()), (points[-1].x(), points[-1].y())


def path_vertices(path):
    """The points where a path's segments meet, its corners and ends."""
    out = []
    for verb, pts, _ in path_points(path):
        if verb == skia.Path.Verb.kMove_Verb:
            out.append((pts[0].x(), pts[0].y()))
        elif verb != skia.Path.Verb.kClose_Verb:
            out.append((pts[-1].x(), pts[-1].y()))
    return out


def join_near_ends(paths):
    """Moves the end of an open stroke onto a corner or end of another stroke
    within JOIN_DISTANCE DIPs of it. Lunicons draws some strokes to meet (the
    reload arrow's arc and its head) with a gap that's invisible at 24px; at
    16 DIPs it's under a pixel, and the two round ends pile into a blob."""
    out = []
    for i, path in enumerate(paths):
        ends = path_ends(path)
        if ends is None:
            out.append(path)
            continue
        others = [v for j, other in enumerate(paths) if j != i
                  for v in path_vertices(other)]
        moved = []
        for end in ends:
            near = min(others, key=lambda v: math.dist(v, end), default=None)
            moved.append(near if near and 0 < math.dist(near, end) < JOIN_DISTANCE
                         else end)
        if tuple(moved) == ends:
            out.append(path)
            continue
        out.append(_move_ends(path, moved[0], moved[1]))
    return out


def _move_ends(path, start, end):
    """`path` with its first point at `start` and its last at `end`."""
    out = skia.Path()
    items = list((verb, [(p.x(), p.y()) for p in pts],
                  it.conicWeight() if verb == skia.Path.Verb.kConic_Verb else 1)
                 for verb, pts, it in path_points(path))
    last = max(k for k, (verb, _, _) in enumerate(items)
               if verb != skia.Path.Verb.kMove_Verb)
    for k, (verb, q, w) in enumerate(items):
        if k == last:
            q[-1] = end
        if verb == skia.Path.Verb.kMove_Verb:
            out.moveTo(*(start if k == 0 else q[0]))
        elif verb == skia.Path.Verb.kLine_Verb:
            out.lineTo(*q[1])
        elif verb == skia.Path.Verb.kQuad_Verb:
            out.quadTo(*q[1], *q[2])
        elif verb == skia.Path.Verb.kConic_Verb:
            out.conicTo(*q[1], *q[2], w)
        elif verb == skia.Path.Verb.kCubic_Verb:
            out.cubicTo(*q[1], *q[2], *q[3])
    return out


def curved_segments(paths):
    """Every curve and diagonal of the paths, each as a path of its own."""
    out = []
    for path in paths:
        for verb, pts, it in path_points(path):
            seg = skia.Path()
            seg.moveTo(pts[0])
            if verb == skia.Path.Verb.kLine_Verb:
                if (abs(pts[0].x() - pts[1].x()) < 1e-3 or
                        abs(pts[0].y() - pts[1].y()) < 1e-3):
                    continue
                seg.lineTo(pts[1])
            elif verb == skia.Path.Verb.kQuad_Verb:
                seg.quadTo(pts[1], pts[2])
            elif verb == skia.Path.Verb.kConic_Verb:
                seg.conicTo(pts[1], pts[2], it.conicWeight())
            elif verb == skia.Path.Verb.kCubic_Verb:
                seg.cubicTo(pts[1], pts[2], pts[3])
            else:
                continue
            out.append(seg)
    # Short ones, like a box's rounded corners, sit between sharp straight
    # lines and would only make blobs. Neighbouring pieces of one curve (a
    # circle is several) count together.
    return _long_runs(out)


def _long_runs(segments):
    """The segments that belong to a run of touching segments at least
    MIN_CURVE_LENGTH DIPs long."""
    def ends(seg):
        return seg.getPoint(0), seg.getPoint(seg.countPoints() - 1)

    def length(seg):
        return skia.PathMeasure(seg, False).getLength()

    runs = []
    for seg in segments:
        start, _ = ends(seg)
        for run in runs:
            if math.dist((start.x(), start.y()),
                         (ends(run[-1])[1].x(), ends(run[-1])[1].y())) < 1e-3:
                run.append(seg)
                break
        else:
            runs.append([seg])
    return [seg for run in runs if sum(map(length, run)) >= MIN_CURVE_LENGTH
            for seg in run]


def _stroke(path, width):
    paint = skia.Paint(Style=skia.Paint.kStroke_Style, StrokeWidth=width,
                       StrokeCap=skia.Paint.kRound_Cap,
                       StrokeJoin=skia.Paint.kRound_Join, AntiAlias=True)
    filled = skia.Path()
    paint.getFillPath(path, filled)
    return filled


def icon_outline(icon, style, size, canvas, stroke=STROKE, fit_pixels=FIT_PIXELS):
    """The icon as one filled skia.Path in canvas DIPs: its grid scaled to
    `size` and centered in `canvas`, strokes `stroke` DIPs wide, and with
    `fit_pixels` its straight edges on whole pixels at 100%."""
    if icon in LUNICONS_TO_NUCLEO:
        return nucleo_outline(LUNICONS_TO_NUCLEO[icon], size, canvas, stroke)
    shapes, stroked = icon_shapes(icon, style)
    scale = size / GRID
    offset = (canvas - size) / 2
    if icon in DOT_ICONS:
        # Restroked, a dot's circle is too small to read at 1.33 DIPs, and
        # thicker it opens into a ring: draw each as a round dot instead.
        result = skia.Path()
        for path in shapes:
            bounds = path.getBounds()
            result.addCircle(bounds.centerX() * scale + offset,
                             bounds.centerY() * scale + offset, DOT_DIAMETER * scale / 2)
        return wind_for_nonzero(result)
    if fit_pixels:
        xs, ys = straight_edges(shapes)
        cxs, cys = curve_extremes(shapes)
        # A stroke whose width is an odd number of pixels is sharp when
        # centered on a pixel; a fill's edges are sharp on pixel boundaries.
        half = 0.5 if stroked and round(stroke) % 2 == 1 else 0.0
        # A stroke between whole pixels has its outer edge fitted instead.
        outer = stroke / 2 if stroked and stroke != round(stroke) else None
        fx = fit_axis(xs, cxs, scale, offset, half, outer, canvas / 2)
        fy = fit_axis(ys, cys, scale, offset, half, outer, canvas / 2)
    else:
        fx = fy = lambda c: c * scale + offset
    paths = [warp(path, fx, fy) for path in shapes]
    if stroked:
        paths = join_near_ends(paths)
    if stroked:
        shapes_out = [_stroke(path, stroke) for path in paths]
        if fit_pixels and outer is None:
            # Fitted straight lines are fully lit, while curves and diagonals
            # spread over pixels and look dimmer, so a shape beads between
            # bright and dim. As in font hinting, curves and diagonals are
            # drawn a little heavier so the whole icon looks evenly lit.
            shapes_out += [_stroke(seg, stroke * CURVE_WEIGHT)
                           for seg in curved_segments(paths)]
    else:
        shapes_out = paths
    result = skia.Path()
    for path in shapes_out:
        result = skia.Op(result, path, skia.PathOp.kUnion_PathOp)
    # Union leaves a path with no overlaps, but its contours are wound for
    # the even-odd rule, so an outline's inner contour can run the same way
    # as its outer one and fill solid under nonzero (which the .icon files and
    # SVG use). Rewind it so nonzero draws exactly the ink.
    return wind_for_nonzero(result)


# --- Zen's Nucleo icons ------------------------------------------------------

# Nucleo's line weight, in its grid's units.
NUCLEO_WEIGHT = 1.5

# Zen draws its 18-unit Nucleo icons in a 16px box. Rime's toolbar grid size
# of 18 DIPs stands for that box (it was picked so Lunicons' reload circle
# came out as wide as Zen's), and so does a 16 DIP canvas the grid fills
# (menus and pinned tiles, where Zen's icons fill their 16px too).
ZEN_BOX = 16


def nucleo_box(size, canvas):
    """The DIPs Nucleo's grid is drawn across, for a Lunicons grid `size`
    DIPs across in `canvas`."""
    if size == canvas == ZEN_BOX:
        return ZEN_BOX
    return size * ZEN_BOX / 18


def nucleo_elements(name):
    """A Nucleo icon's grid size and its shapes, each ('stroke', path) or
    ('fill', path), with fill and stroke inherited as SVG does."""
    text = (NUCLEO_DIR / f'{name}.svg').read_text(encoding='utf-8')
    root = ET.fromstring(text[text.index('<svg'):])
    box = root.get('viewBox', '').split()
    if len(box) != 4 or box[:2] != ['0', '0'] or box[2] != box[3]:
        sys.exit(f'error: Nucleo {name}.svg has no square viewBox')
    shapes = []

    def walk(el, inherited):
        attrs = dict(inherited)
        attrs.update((k, v) for k, v in el.attrib.items()
                     if k in ('fill', 'stroke', 'fill-rule'))
        tag = el.tag.split('}')[-1]
        if tag == 'defs':
            return
        path = element_path(el)
        if path is not None:
            if attrs.get('stroke', 'none') != 'none':
                shapes.append(('stroke', path))
            if attrs.get('fill', 'black') != 'none':
                filled = skia.Path(path)
                if attrs.get('fill-rule') == 'evenodd':
                    filled.setFillType(skia.PathFillType.kEvenOdd)
                shapes.append(('fill', filled))
        for child in el:
            walk(child, attrs)

    walk(root, {})
    return float(box[2]), shapes


def nucleo_outline(name, size, canvas, stroke):
    """A Nucleo icon as one filled skia.Path in canvas DIPs, drawn as Zen
    draws it but at Rime's weight: its grid is nucleo_box() DIPs across and
    centered in `canvas`, strokes are `stroke` DIPs wide, and filled lines
    (Nucleo's 1.5 units) are grown or thinned to `stroke` too. Nothing is
    fitted to pixels: in Zen's 16px box, centered on whole DIPs, Nucleo's
    lines already land as they do in Zen."""
    grid, shapes = nucleo_elements(name)
    box = nucleo_box(size, canvas)
    scale = box / grid
    offset = (canvas - box) / 2
    matrix = skia.Matrix.Scale(scale, scale)
    matrix.postTranslate(offset, offset)
    result = skia.Path()
    for mode, shape in shapes:
        path = skia.Path(shape)
        path.transform(matrix)
        if mode == 'stroke':
            path = _stroke(path, stroke)
        else:
            # Stroking a fill's outline covers half the width on each side, so
            # adding or cutting it changes each line's weight by that width.
            delta = stroke - NUCLEO_WEIGHT * scale
            if abs(delta) > 0.01:
                op = skia.PathOp.kUnion_PathOp if delta > 0 else skia.PathOp.kDifference_PathOp
                path = skia.Op(path, _stroke(path, abs(delta)), op)
        result = skia.Op(result, path, skia.PathOp.kUnion_PathOp)
    return wind_for_nonzero(result)


def icon_source(icon, style):
    """Where an icon's shape comes from, for comments."""
    if icon in LUNICONS_TO_NUCLEO:
        return 'Nucleo %s (from Zen)' % LUNICONS_TO_NUCLEO[icon]
    return 'Lunicons %s (%s)' % (icon, style)


def wind_for_nonzero(path):
    """`path` (even-odd, no overlaps) with each contour wound clockwise when
    nested an even number of times and counterclockwise when odd, so the
    nonzero rule fills what even-odd did. (skia.AsWinding misses holes that
    share edges, such as the two halves of the sidebar icon.)"""
    contours, current = [], None
    it = skia.Path.Iter(path, False)
    while True:
        verb, pts = it.next()
        if verb == skia.Path.Verb.kDone_Verb:
            break
        if verb == skia.Path.Verb.kMove_Verb:
            current = skia.Path()
            current.moveTo(pts[0])
            contours.append(current)
        elif verb == skia.Path.Verb.kLine_Verb:
            current.lineTo(pts[1])
        elif verb == skia.Path.Verb.kQuad_Verb:
            current.quadTo(pts[1], pts[2])
        elif verb == skia.Path.Verb.kConic_Verb:
            current.conicTo(pts[1], pts[2], it.conicWeight())
        elif verb == skia.Path.Verb.kCubic_Verb:
            current.cubicTo(pts[1], pts[2], pts[3])
        elif verb == skia.Path.Verb.kClose_Verb:
            current.close()

    def area(contour):
        # Signed area of the control polygon: enough to tell the direction.
        pts = contour.getPoints(contour.countPoints())
        return sum(a.x() * b.y() - b.x() * a.y()
                   for a, b in zip(pts, pts[1:] + pts[:1])) / 2

    def inside_point(contour):
        # A point just inside the contour's own ink: the midpoint of its first
        # edge, nudged toward the side the even-odd fill of it alone covers.
        pts = contour.getPoints(contour.countPoints())
        a, b = pts[0], pts[1]
        mx, my = (a.x() + b.x()) / 2, (a.y() + b.y()) / 2
        nx, ny = -(b.y() - a.y()), b.x() - a.x()
        length = math.hypot(nx, ny) or 1
        for sign in (1, -1):
            p = (mx + sign * nx / length * 0.01, my + sign * ny / length * 0.01)
            if contour.contains(*p):
                return p
        return mx, my

    out = skia.Path()
    for i, contour in enumerate(contours):
        x, y = inside_point(contour)
        depth = sum(1 for j, other in enumerate(contours)
                    if j != i and other.contains(x, y))
        clockwise = area(contour) > 0  # y points down
        if clockwise != (depth % 2 == 0):
            reversed_path = skia.Path()
            reversed_path.reverseAddPath(contour)
            contour = reversed_path
        out.addPath(contour)
    out.setFillType(skia.PathFillType.kWinding)
    return out


# --- Skia path to vector icon commands ---------------------------------------

def fmt(v):
    v = round(v, 3)
    if v == int(v):
        return str(int(v))
    return ('%.3f' % v).rstrip('0').rstrip('.') + 'f'


def commands(path, scale, dx, dy):
    t = lambda px, py: (fmt(px * scale + dx), fmt(py * scale + dy))
    out = []
    it = skia.Path.Iter(path, False)
    while True:
        verb, pts = it.next()
        if verb == skia.Path.Verb.kDone_Verb:
            break
        if verb == skia.Path.Verb.kMove_Verb:
            # Every contour stays in one path: Chromium fills each NEW_PATH on
            # its own, which would paint an outline's holes in solid.
            out.append('MOVE_TO, %s, %s' % t(pts[0].x(), pts[0].y()))
        elif verb == skia.Path.Verb.kLine_Verb:
            out.append('LINE_TO, %s, %s' % t(pts[1].x(), pts[1].y()))
        elif verb == skia.Path.Verb.kQuad_Verb:
            out.append('QUADRATIC_TO, %s, %s, %s, %s' %
                       (*t(pts[1].x(), pts[1].y()), *t(pts[2].x(), pts[2].y())))
        elif verb == skia.Path.Verb.kConic_Verb:
            # Chromium icons have no conics: split into quadratics.
            quads = skia.Path.ConvertConicToQuads(pts[0], pts[1], pts[2],
                                                  it.conicWeight(), 2)
            for k in range(1, len(quads), 2):
                out.append('QUADRATIC_TO, %s, %s, %s, %s' %
                           (*t(quads[k].x(), quads[k].y()),
                            *t(quads[k + 1].x(), quads[k + 1].y())))
        elif verb == skia.Path.Verb.kCubic_Verb:
            out.append('CUBIC_TO, %s, %s, %s, %s, %s, %s' %
                       (*t(pts[1].x(), pts[1].y()), *t(pts[2].x(), pts[2].y()),
                        *t(pts[3].x(), pts[3].y())))
        elif verb == skia.Path.Verb.kClose_Verb:
            out.append('CLOSE')
    return out


def icon_commands(icon, style, size, canvas, stroke_canvas=None):
    if stroke_canvas is None:
        # Drawn at its canvas size.
        path = icon_outline(icon, style, size, canvas)
    else:
        # Drawn at its button's size, so pixels can't be fitted.
        path = icon_outline(icon, style, size, canvas, stroke_canvas, fit_pixels=False)
    return commands(path, 1, 0, 0)


def write_cc(filename, header, icons):
    out = [HEADER.format(header=header).rstrip('\n')]
    for entry in icons:
        name, icon, style, size, canvas = entry[:5]
        stroke_canvas = entry[5] if len(entry) > 5 else None
        base = name[1:-4]
        out.append('\n// %s at %s DIPs.' % (icon_source(icon, style), fmt(size).rstrip('f')))
        out.append('VECTOR_ICON_REP_TEMPLATE(k%sPath, CANVAS_DIMENSIONS, %d,' % (base, canvas))
        out.append('FILL_RULE_NONZERO,')
        out.append(',\n'.join(icon_commands(icon, style, size, canvas, stroke_canvas)) + ')')
        out.append('VECTOR_ICON_TEMPLATE_CC(k%sRepList, %s, {k%sPath})' % (base, name, base))
    out.append('\n}  // namespace rime')
    (VIEWS / filename).write_text('\n'.join(out) + '\n', encoding='utf-8', newline='\n')
    print(f'wrote {VIEWS / filename}')


# --- Chromium's icons and the settings window --------------------------------

# Chromium icons replaced by Lunicons, keyed by the Segoe Fluent name each one
# had in fluent_icons.py's ICON_FILES, which still lists their paths, canvases
# and flags: Fluent name -> Lunicons icon. Which are solid is SOLID_PATHS'
# call, not the Fluent name's.
# The window's caption buttons (Fluent's Chrome* glyphs) stay Segoe Fluent, as
# Windows draws them, and are left to fluent_icons.py --icon-files.
FLUENT_TO_LUNICONS = {
    'Add': 'plus', 'Remove': 'minus', 'Cancel': 'x',
    'Back': 'arrow-left', 'Forward': 'arrow-right',
    'Down': 'arrow-down', 'Up': 'arrow-up',
    'Refresh': 'refresh', 'Sync': 'refresh-2', 'History': 'history',
    'Home': 'home', 'Settings': 'settings-2', 'SettingsSolid': 'settings-2',
    'Print': 'printer', 'ZoomIn': 'zoom-in', 'ZoomOut': 'zoom-out',
    'FullScreen': 'fullscreen', 'Cut': 'scissors', 'Paste': 'clipboard',
    'Copy': 'copy', 'Delete': 'trash', 'DeveloperTools': 'wrench',
    'ChevronRight': 'chevron-right', 'ChevronLeft': 'chevron-left',
    'ChevronDown': 'chevron-down', 'ChevronUp': 'chevron-up',
    'AddToGroup': 'plus-square', 'StackedExpand': 'tabs', 'StackedClose': 'x-square',
    'PopOut': 'external-link-2', 'Edit': 'pencil', 'Download': 'download',
    'InPrivate': 'incognito', 'Search': 'search', 'FavoriteList': 'bookmarks',
    'FavoriteStar': 'star', 'FavoriteStarFill': 'star',
    'Unknown': 'help-circle', 'Feedback': 'feedback', 'Code': 'code',
    'SignOut': 'log-out', 'GridView': 'apps', 'ReadingMode': 'book-open',
    'QRCode': 'qr-code', 'ProjectToDevice': 'cast', 'RectangularClipping': 'screenshot',
    'Website': 'web-page', 'SpeedHigh': 'gauge', 'Stopwatch': 'timer',
    'Recent': 'clock', 'LightningBolt': 'bolt', 'Attach': 'paperclip',
    'AddTo': 'plus-circle', 'Pin': 'pin', 'PinFill': 'pin',
    'Unpin': 'pin-off', 'DockLeft': 'sidebar', 'DockRight': 'sidebar-right',
    'DockBottom': 'panel-bottom', 'More': 'more-horizontal',
    'CheckMark': 'check', 'CompletedSolid': 'check-circle',
    'CheckList': 'checklist', 'RadioBtnOn': 'record',
    'ErrorBadge': 'x-circle', 'StatusErrorFull': 'x-circle',
    'Info': 'info', 'InfoSolid': 'info',
    'Warning': 'alert-triangle', 'WarningSolid': 'alert-triangle',
    'Error': 'alert-circle', 'ReportHacked': 'shield-alert', 'Shield': 'shield',
    'Equalizer': 'sliders', 'Lock': 'lock', 'Unlock': 'lock-open', 'Link': 'link',
    'Globe': 'globe', 'Video': 'video', 'VideoSolid': 'video',
    'Microphone': 'mic', 'MicOff': 'mic-off', 'POI': 'map-pin',
    'Ringer': 'bell', 'MobNotificationBellFilled': 'bell',
    'RingerSilent': 'bell-off', 'Sensor': 'signal', 'USB': 'usb',
    'Bluetooth': 'bluetooth', 'KeyboardClassic': 'keyboard', 'Volume': 'volume',
    'Mute': 'volume-x', 'StartPresenting': 'screen-share', 'Headphone': 'headphones',
    'Fingerprint': 'fingerprint', 'FIDOPasskey': 'key', 'Permissions': 'lock-password',
    'Smartcard': 'id-card', 'GatewayRouter': 'router', 'Ethernet': 'ethernet',
    'View': 'eye', 'Hide': 'eye-off', 'OpenInNewWindow': 'external-link',
    'SplitView': 'layout-columns', 'Folder': 'folder',
    'FolderFill': 'folder', 'FolderOpen': 'folder-open',
    'Contact': 'user-circle', 'ContactSolid': 'user-circle',
    'Contact2': 'user-square', 'AddFriend': 'user-plus', 'PaymentCard': 'credit-card',
    'Devices2': 'devices', 'TVMonitor': 'monitor', 'DeviceLaptopNoPic': 'laptop',
    'CellPhone': 'smartphone', 'Speakers': 'speaker', 'Play': 'play',
    'PlaySolid': 'play', 'Pause': 'pause', 'CirclePause': 'pause-circle',
    'Next': 'skip-forward', 'Previous': 'skip-back', 'UpdateRestore': 'rotate-ccw',
    'SkipBack10': 'rewind', 'Subtitles': 'captions', 'Send': 'send',
    'SendFill': 'send', 'Share': 'share', 'Sort': 'arrow-up-down',
    'CalculatorEqualTo': 'equal', 'Dictionary': 'book', 'Brightness': 'sun',
    'Like': 'thumbs-up', 'LikeSolid': 'thumbs-up',
    'Dislike': 'thumbs-down', 'DislikeSolid': 'thumbs-down',
    'Undo': 'undo', 'Mail': 'mail', 'Message': 'message', 'Phone': 'phone',
    'HangUp': 'phone', 'Calendar': 'calendar', 'Document': 'file-text',
    'Page': 'file', 'QuickNote': 'sticky-note', 'Scan': 'scan', 'Photo': 'image',
    'Lightbulb': 'lightbulb', 'Tag': 'tag', 'Shop': 'shopping-bag',
    'Airplane': 'plane', 'Car': 'car', 'Work': 'briefcase', 'Beaker': 'flask',
    'Game': 'gamepad', 'Font': 'font', 'Puzzle': 'widget', 'Favicon': 'window',
    'Save': 'save', 'Target': 'target', 'ReadingList': 'list',
    'MiniContract2': 'picture-in-picture', 'Backspace': 'backspace',
    'Database': 'database',
}

# Paths whose Lunicons icon differs from their Fluent name's: path stem ->
# Lunicons icon. Fluent lacked these, so fluent_icons.py drew them with flags
# (a doubled chevron, rotated dots) or a near glyph.
PATH_ICONS = {
    'keyboard_double_arrow_right': 'chevrons-right',
    'more_vert': 'more-vertical',
    'bluetooth_connected': 'bluetooth-connected',
    'tv': 'tv',
    'person_filled': 'user',
    'arrow_drop_down': 'chevron-down',
    'arrow_drop_up': 'chevron-up',
    'edit_square': 'edit',
    'find_in_page': 'search-text',
}

# Chromium icons drawn solid: none. The user tried solid for "on" states
# (rating stars, pinned, selected thumbs) and asked for outline everywhere, so
# Chromium's filled icons are drawn outline too. A state that needs telling
# apart gets a color instead, as the bookmarked ribbon does.
SOLID_PATHS = set()
# Icons drawn at full size although Chrome's original was smaller.
FULL_SIZE_PATHS = {'find_in_page'}

# The sizes, in DIPs, each .icon file has a rep for, largest first, so
# Chromium never scales one: it draws the rep of the size it asks for.
REP_CANVASES = (32, 24, 20, 18, 16)


def rep_size(canvas):
    """The grid size for a `canvas` DIP rep: the toolbar's 18 at 18 and 20 DIPs,
    the whole canvas at 16 (menus, where Zen's icons fill their 16px too), and
    nine tenths of it at the larger sizes."""
    return min(canvas, max(18, 0.9 * canvas))


def rep_stroke(canvas):
    """The stroke for a `canvas` DIP rep: STROKE up to 20 DIPs, then growing
    with the icon, so large icons don't look spindly."""
    return max(STROKE, canvas / 15)


def icon_file_entries():
    """(path, Lunicons icon, style, scale, flags, Fluent name) for each
    Chromium icon Lunicons replaces. `scale` keeps an icon that fluent_icons.py
    drew smaller than usual (a *_small variant) as much smaller."""
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import fluent_icons
    for path, canvas, _, em, flags, label in fluent_icons.ICON_FILES:
        if label.startswith('Chrome'):
            continue  # Caption buttons stay Segoe Fluent.
        stem = path.rsplit('/', 1)[1][:-len('.icon')]
        icon = FLUENT_TO_LUNICONS[label]
        icon = PATH_ICONS.get(stem, icon)
        style = 'solid' if stem in SOLID_PATHS else 'outline'
        # Chrome draws a few icons small; Lunicons' fill their box evenly.
        scale = 1.0 if stem in FULL_SIZE_PATHS else min(1.0, em / (0.8 * canvas))
        yield path, icon, style, scale, flags, label


def write_icon_files(out_dirs):
    count = 0
    for path, icon, style, scale, flags, label in icon_file_entries():
        if icon in LUNICONS_TO_NUCLEO:
            origin = 'Nucleo (https://nucleoapp.com)'
        else:
            origin = 'Lunicons (https://lunicons.app)'
        lines = ['// Generated by rime/devutils/lunicons_icons.py from %s,' % origin,
                 '// used under its license, not the GPL: %s, replacing Segoe '
                 'Fluent %s.' % (icon_source(icon, style), label)]
        for canvas in REP_CANVASES:
            outline = icon_outline(icon, style, rep_size(canvas) * scale, canvas,
                                   stroke=rep_stroke(canvas))
            lines += ['', 'CANVAS_DIMENSIONS, %d,' % canvas]
            if flags & 2:  # fluent_icons.FLIP
                lines.append('FLIPS_IN_RTL,')
            lines.append('FILL_RULE_NONZERO,')
            lines.append(',\n'.join(commands(outline, 1, 0, 0)))
        for out_dir in out_dirs:
            target = Path(out_dir) / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text('\n'.join(lines) + ',\n', encoding='utf-8', newline='\n')
        count += 1
    print('wrote %d icon files to %s' % (count, ', '.join(map(str, out_dirs))))


# Rime's settings window icons: settings page name -> Lunicons icon, written
# as SVG path data in a 16 DIP box to rime_window_icons.ts.
SETTINGS_WINDOW_ICONS = {
    'general': 'settings-2', 'appearance': 'palette', 'layout': 'sidebar',
    'tabs': 'tabs', 'links': 'link', 'search': 'search', 'advanced': 'sliders',
    'privacy': 'shield', 'services': 'globe', 'passwords': 'key',
    'siteSettings': 'web-page', 'extensions': 'widget', 'languages': 'translate',
    'accessibility': 'accessibility', 'shortcuts': 'keyboard',
    'performance': 'gauge', 'allSettings': 'list', 'about': 'info',
    'openExternal': 'external-link',
}
SETTINGS_TS = (ROOT / 'rime' / 'chromium' / 'chrome' / 'browser' / 'resources' /
               'settings' / 'rime_window_icons.ts')


def svg_path_data(path):
    def pt(p):
        return '%s %s' % (fmt(p.x()).rstrip('f'), fmt(p.y()).rstrip('f'))
    out = []
    it = skia.Path.Iter(path, False)
    while True:
        verb, pts = it.next()
        if verb == skia.Path.Verb.kDone_Verb:
            break
        if verb == skia.Path.Verb.kMove_Verb:
            out.append('M' + pt(pts[0]))
        elif verb == skia.Path.Verb.kLine_Verb:
            out.append('L' + pt(pts[1]))
        elif verb == skia.Path.Verb.kQuad_Verb:
            out.append('Q' + pt(pts[1]) + ' ' + pt(pts[2]))
        elif verb == skia.Path.Verb.kConic_Verb:
            quads = skia.Path.ConvertConicToQuads(pts[0], pts[1], pts[2],
                                                  it.conicWeight(), 2)
            for k in range(1, len(quads), 2):
                out.append('Q' + pt(quads[k]) + ' ' + pt(quads[k + 1]))
        elif verb == skia.Path.Verb.kCubic_Verb:
            out.append('C' + ' '.join(pt(q) for q in pts[1:4]))
        elif verb == skia.Path.Verb.kClose_Verb:
            out.append('Z')
    return ''.join(out)


def write_settings_window_icons():
    out = ['// You can use, redistribute, and/or modify this source code under',
           '// the terms of the GPL-3.0 license that can be found in the LICENSE file.',
           '//',
           '// The icon shapes are Lunicons (https://lunicons.app) and Nucleo',
           '// (https://nucleoapp.com), used under their licenses, not the GPL. See',
           '// rime/README.md.',
           '',
           '// Generated by rime/devutils/lunicons_icons.py. Do not edit by hand. SVG',
           '// path data in a 16 by 16 box.',
           '',
           'export const ICONS: Record<string, string> = {']
    for name, icon in SETTINGS_WINDOW_ICONS.items():
        out.append('  // %s.' % icon_source(icon, 'outline'))
        out.append("  %s:\n      '%s'," % (name, svg_path_data(icon_outline(icon, 'outline', 16, 16))))
    out.append('};')
    SETTINGS_TS.write_text('\n'.join(out) + '\n', encoding='utf-8', newline='\n')
    print(f'wrote {SETTINGS_TS}')


def write_files_preview():
    """build/lunicons/preview-files.png: every Chromium icon at 16 and 20 DIPs
    at 100%, then its 20 DIP rep enlarged 4 times, on dark and light."""
    entries = list(icon_file_entries())
    per_row, cell = 24, 92
    rows = math.ceil(len(entries) / per_row)
    surface = skia.Surface(per_row * cell, rows * cell * 2)
    out = surface.getCanvas()
    font = skia.Font(skia.Typeface("Segoe UI"), 9)
    for band, (bg, fg) in enumerate([(0xFF252525, 0xFFE8E8E8), (0xFFEEEEEE, 0xFF1A1A1A)]):
        y0 = band * rows * cell
        out.drawRect(skia.Rect.MakeXYWH(0, y0, per_row * cell, rows * cell), skia.Paint(Color=bg))
        paint = skia.Paint(Color=fg, AntiAlias=True)
        for k, (path, icon, style, scale, _, _) in enumerate(entries):
            x, y = (k % per_row) * cell, y0 + (k // per_row) * cell
            for j, canvas in enumerate((16, 20)):
                outline = icon_outline(icon, style, rep_size(canvas) * scale, canvas,
                                       stroke=rep_stroke(canvas))
                out.save(); out.translate(x + 4 + j * 22, y + 4); out.drawPath(outline, paint); out.restore()
                if canvas == 20:
                    tile = skia.Surface(20, 20)
                    tile.getCanvas().clear(bg)
                    tile.getCanvas().drawPath(outline, paint)
                    out.drawImageRect(tile.makeImageSnapshot(), skia.Rect.MakeXYWH(x + 4, y + 26, 60, 60),
                                      skia.SamplingOptions(skia.FilterMode.kNearest))
            out.drawString(path.rsplit('/', 1)[1][:-5][:14], x + 48, y + 14, font,
                           skia.Paint(Color=0xFF888888, AntiAlias=True))
    surface.makeImageSnapshot().save(str(SVG_DIR / 'preview-files.png'), skia.kPNG)
    print(f'wrote {SVG_DIR / "preview-files.png"}')


# --- Checks -----------------------------------------------------------------

def _mask(path, canvas, scale=1.0):
    surface = skia.Surface(math.ceil(canvas * scale), math.ceil(canvas * scale))
    canvas_ = surface.getCanvas()
    canvas_.clear(0)
    canvas_.scale(scale, scale)
    canvas_.drawPath(path, skia.Paint(Color=skia.ColorWHITE, AntiAlias=True))
    return surface.makeImageSnapshot()


def drawn_icons():
    """(name, Lunicons icon, the path drawn, canvas) for every icon drawn at
    its canvas size, the ones fitted to pixels."""
    for name, icon, style, size, canvas, *stroke in ASIDE_ICONS + TAB_ROW_ICONS + PINNED_TILE_ICONS:
        if stroke and stroke[0] is not None:
            continue
        yield name, icon, icon_outline(icon, style, size, canvas), canvas


def check():
    """Smooth icons only look like one set if they share one stroke and a size
    or two: every icon drawn at its canvas size must be at one of ICON_SIZES,
    and none may carry a stroke of its own. Whether they look right is for
    the preview."""
    failures = []
    for name, icon, style, size, canvas, *stroke in ASIDE_ICONS + TAB_ROW_ICONS + PINNED_TILE_ICONS:
        if stroke and stroke[0] is not None:
            continue  # Drawn at its button's size, with a stroke to match.
        if size not in ICON_SIZES:
            failures.append(f'{name} ({icon}): size {size}, not one of {ICON_SIZES}')
    if failures:
        print('\n'.join(['error: icons that would not match the set:'] +
                        ['  ' + f for f in failures]), file=sys.stderr)
        return False
    return True


def write_preview():
    """build/lunicons/preview.png: every icon at 100%, 125% and 150%, then at
    100% enlarged 8 times without smoothing, on dark and light backgrounds."""
    icons = list(drawn_icons())
    cell, zoom, gap = 32, 8, 16
    scales = (1, 1.25, 1.5)
    band = len(scales) * cell + 20 * zoom + gap
    width = max(len(icons) * cell, sum(c * zoom + gap for *_, c in icons))
    surface = skia.Surface(width, 2 * band)
    out = surface.getCanvas()
    for row, (bg, fg) in enumerate([(0xFF252525, 0xFFE8E8E8), (0xFFEEEEEE, 0xFF1A1A1A)]):
        y = row * band
        out.drawRect(skia.Rect.MakeXYWH(0, y, width, band), skia.Paint(Color=bg))
        paint = skia.Paint(Color=fg, AntiAlias=True)
        for scale in scales:
            for k, (_, _, path, _) in enumerate(icons):
                out.save()
                out.translate(k * cell + 4, y + 4)
                out.scale(scale, scale)
                out.drawPath(path, paint)
                out.restore()
            y += cell
        x = 4
        for _, _, path, canvas in icons:
            tile = skia.Surface(canvas, canvas)
            tile.getCanvas().clear(bg)
            tile.getCanvas().drawPath(path, paint)
            out.drawImageRect(tile.makeImageSnapshot(),
                              skia.Rect.MakeXYWH(x, y, canvas * zoom, canvas * zoom),
                              skia.SamplingOptions(skia.FilterMode.kNearest))
            x += canvas * zoom + gap
    SVG_DIR.mkdir(parents=True, exist_ok=True)
    surface.makeImageSnapshot().save(str(SVG_DIR / 'preview.png'), skia.kPNG)
    print(f'wrote {SVG_DIR / "preview.png"}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--fetch', action='store_true',
                        help='download the SVGs into build/lunicons (needs LUNICONS_KEY)')
    parser.add_argument('--out', action='append',
                        help='tree to also write the .icon files into, e.g. build/src')
    args = parser.parse_args()
    if args.fetch:
        fetch()
        return
    missing = [f'{s}/{i}.svg' for i, s in sorted(all_icons())
               if i not in LUNICONS_TO_NUCLEO and not (SVG_DIR / s / f'{i}.svg').exists()]
    if missing:
        sys.exit('error: missing %s; run with --fetch first' % ', '.join(missing))
    missing = sorted({LUNICONS_TO_NUCLEO[i] for i, _ in all_icons() if i in LUNICONS_TO_NUCLEO
                      and not (NUCLEO_DIR / f'{LUNICONS_TO_NUCLEO[i]}.svg').exists()})
    if missing:
        sys.exit('error: missing Nucleo %s; run nucleo_icons.py first' % ', '.join(missing))
    write_preview()
    if not check():
        sys.exit(1)
    write_cc('aside_icons.cc', 'aside_icons.h', ASIDE_ICONS)
    write_cc('tab_row_icons.cc', 'tab_row_icons.h', TAB_ROW_ICONS)
    write_cc('pinned_tile_icons.cc', 'pinned_tile_icons.h', PINNED_TILE_ICONS)
    write_files_preview()
    write_icon_files([ROOT / 'rime' / 'chromium'] + [Path(d) for d in args.out or []])
    write_settings_window_icons()


if __name__ == '__main__':
    main()
