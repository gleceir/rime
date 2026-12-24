#!/usr/bin/env python3
# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.
"""Renders Rime's branding from resources/branding into rime/resources.

app-icon.svg, the mark in frost with no tile behind it, gives the app,
document and Start tile icons and the full-color logos. app-icon-flat.svg, the same icon on
teal, gives the color vector icon. logo.svg, the mark on its own, gives
the monochrome logos, the browser's vector icons and the favicons.

The mark is either one filled path, used as it is, or polygons with a thick
round-joined stroke. Chromium's vector icons can't stroke, so a stroke is turned
into the outline it draws: each polygon grown by half the stroke width, with an
arc at each corner.

Every bitmap is rasterized from the SVGs at its final pixel size, by a headless
Chromium, instead of being scaled down from one large image, so small icons
stay sharp. The vector icons Chromium draws itself (.icon files) are converted
from the same paths. The outputs are committed, so builds don't need this.

Usage: python rime/devutils/render_branding.py [--chrome path/to/chrome.exe]
"""

import argparse
import base64
import math
import re
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
BRANDING = ROOT / 'resources' / 'branding'
APP_ICON_SVG = BRANDING / 'app-icon.svg'
FLAT_ICON_SVG = BRANDING / 'app-icon-flat.svg'
LOGO_SVG = BRANDING / 'logo.svg'
OUT = ROOT / 'rime' / 'resources'
HELIUM_BRANDING = ROOT / 'helium-chromium' / 'resources' / 'branding'
DEFAULT_CHROME = ROOT / 'build' / 'src' / 'out' / 'Default' / 'chrome.exe'

SVG_NS = '{http://www.w3.org/2000/svg}'
# Helium's app icon leaves this much room around its rounded square.
APP_MARGIN = 0.02
# Sizes Windows picks from in an .ico, for every DPI and view.
ICO_SIZES = (16, 20, 24, 32, 40, 48, 64, 72, 96, 128, 256)
# Grey of Chromium's monochrome product logo.
MONO_GREY = '#3C4044'
# Size of the mark in the new tab page's tab icon.
NTP_SCALE = 13 / 16


def _paths(parent):
    """The <path> elements directly in `parent`."""
    return parent.findall(f'{SVG_NS}path')


def _viewbox(root):
    return [float(v) for v in root.get('viewBox').replace(',', ' ').split()]


def _polygons(d):
    """The polygons of path data made only of M, L and Z."""
    polygons = []
    for part in re.findall(r'M[^M]*', d.strip()):
        assert re.fullmatch(r'M[\d.\s,L-]*Z\s*', part), 'the mark is expected to be polygons'
        numbers = [float(n) for n in re.findall(r'-?[\d.]+', part)]
        polygons.append(list(zip(numbers[::2], numbers[1::2])))
    return polygons


def _grown(polygon, r):
    """SVG path data for a convex polygon grown by `r` with round corners, which
    is what a fill and a round-joined stroke `2r` wide draw together. Every
    outline runs clockwise, so they join under the nonzero fill rule."""
    area = sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in
               zip(polygon, polygon[1:] + polygon[:1]))
    if area < 0:
        polygon = polygon[::-1]
    n = len(polygon)
    normals = []
    for i in range(n):
        (x0, y0), (x1, y1) = polygon[i], polygon[(i + 1) % n]
        length = math.hypot(x1 - x0, y1 - y0)
        normals.append(((y1 - y0) / length, (x0 - x1) / length))
    f = lambda v: f'{v:.2f}'
    out = []
    for i in range(n):
        (x0, y0), (x1, y1) = polygon[i], polygon[(i + 1) % n]
        nx, ny = normals[i]
        mx, my = normals[(i + 1) % n]
        if i == 0:
            out.append(f'M{f(x0 + r * nx)} {f(y0 + r * ny)}')
        out.append(f'L{f(x1 + r * nx)} {f(y1 + r * ny)}')
        out.append(f'A{f(r)} {f(r)} 0 0 1 {f(x1 + r * mx)} {f(y1 + r * my)}')
    return ''.join(out) + 'Z'


def _outline_points(d):
    """Points along a filled path of lines and circular arcs under 180 degrees,
    close enough together to measure it by."""
    points = []
    for command in path_to_icon(d, lambda p: p):
        if command[0] == 'CLOSE':
            continue
        assert command[0] != 'CUBIC_TO', 'the mark is expected to be lines and arcs'
        end = command[-2:]
        if command[0] == 'ARC_TO':
            (x0, y0), (x1, y1) = points[-1], end
            r, _, _, large, sweep = command[1:6]
            assert not large
            chord = math.dist((x0, y0), end)
            # The center is this far off the chord's middle.
            off = math.sqrt(max(r * r - chord * chord / 4, 0)) * (1 if sweep else -1)
            cx = (x0 + x1) / 2 - (y1 - y0) / chord * off
            cy = (y0 + y1) / 2 + (x1 - x0) / chord * off
            a0 = math.atan2(y0 - cy, x0 - cx)
            turn = math.remainder(math.atan2(y1 - cy, x1 - cx) - a0, math.tau)
            points += [(cx + r * math.cos(a0 + turn * i / 64),
                        cy + r * math.sin(a0 + turn * i / 64)) for i in range(1, 64)]
        points.append(end)
    return points


def _drawing(svg_file):
    """The file's SVG without its <metadata>."""
    text = svg_file.read_text(encoding='utf-8')
    text = re.sub(r'<metadata>.*?</metadata>', '', text, flags=re.S)
    return re.sub(r'\s*xmlns:c2pa="[^"]*"', '', text).strip()


class Logo:
    """The mark from logo.svg, and the icons from app-icon.svg and
    app-icon-flat.svg.

    Only the drawing is read: the files' <metadata> is left out of everything
    rendered from them."""

    def __init__(self, logo_svg, app_svg, flat_svg):
        logo = ET.parse(logo_svg).getroot()
        x, y, w, h = _viewbox(logo)
        assert (x, y, w, h) == (0, 0, w, w), 'logo.svg is expected to be square'
        self.size = w
        path, = _paths(logo)
        self.mark_color = path.get('fill')
        radius = float(path.get('stroke-width', 0)) / 2
        if radius:
            assert path.get('stroke-linejoin') == 'round'
            polygons = _polygons(path.get('d'))
            self.mark_ds = [_grown(polygon, radius) for polygon in polygons]
        else:
            polygons = [_outline_points(path.get('d'))]
            self.mark_ds = [path.get('d')]
        # The square around the canvas's center that just holds the mark, for
        # logos that fill their canvas.
        c = w / 2
        half = max(abs(v - c) + radius for polygon in polygons for p in polygon for v in p)
        self.mark_half = math.ceil(half)

        self.app_svg = _drawing(app_svg)
        assert _viewbox(ET.fromstring(self.app_svg)) == [0, 0, w, w], \
            'app-icon.svg is expected to have the same canvas as logo.svg'
        assert path.get('d') in self.app_svg, \
            'app-icon.svg is expected to hold the same mark as logo.svg'

        flat = ET.parse(flat_svg).getroot()
        assert _viewbox(flat) == [0, 0, w, w]
        tile, glyph = _paths(flat)
        assert glyph.get('d') == path.get('d'), \
            'app-icon-flat.svg is expected to hold the same mark as logo.svg'
        self.tile_color, self.tile_d = tile.get('fill'), tile.get('d')
        self.glyph_color = glyph.get('fill')

    def _mark(self, fill):
        paths = ''.join(f'<path d="{d}"/>' for d in self.mark_ds)
        return f'<g fill="{fill}">{paths}</g>'

    def color_svg(self, margin=0.0):
        """The app icon, with `margin` of its size added around it."""
        pad = self.size * margin
        box = self.size + 2 * pad
        return re.sub(r'viewBox="[^"]*"', f'viewBox="{-pad:g} {-pad:g} {box:g} {box:g}"',
                      self.app_svg, count=1)

    def mark_box_str(self):
        """The viewBox of the square that just holds the mark."""
        c, r = self.size / 2, self.mark_half
        return f'{c - r:g} {c - r:g} {2 * r:g} {2 * r:g}'

    def glyph_svg(self, fill=None, scale=1.0):
        """The mark alone in one color (its own by default), centered at `scale`
        of the box's size (filling it by default)."""
        c, r = self.size / 2, self.mark_half / scale
        box = f'{c - r:g} {c - r:g} {2 * r:g} {2 * r:g}'
        return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{box}">'
                f'{self._mark(fill or self.mark_color)}</svg>')

    def logo_svg(self):
        """The mark as logo.svg draws it, in its own margin."""
        return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {self.size:g} '
                f'{self.size:g}">{self._mark(self.mark_color)}</svg>')

    def small_d(self, box=100):
        """The mark's outline scaled so its square fills 0 to `box`, for inlining."""
        low = self.size / 2 - self.mark_half
        s = box / (2 * self.mark_half)
        def scaled(d):
            out = []
            for command in path_to_icon(d, lambda p: ((p[0] - low) * s, (p[1] - low) * s)):
                f = lambda v: f'{v:.2f}'.rstrip('0').rstrip('.')
                if command[0] == 'MOVE_TO':
                    out.append(f'M{f(command[1])} {f(command[2])}')
                elif command[0] == 'LINE_TO':
                    out.append(f'L{f(command[1])} {f(command[2])}')
                elif command[0] == 'ARC_TO':
                    rx, ry, angle, large, sweep, x, y = command[1:]
                    out.append(f'A{f(rx)} {f(ry)} {angle:g} {large} {sweep} {f(x)} {f(y)}')
                else:
                    out.append('Z')
            return ''.join(out)
        return ''.join(scaled(d) for d in self.mark_ds)


def rasterize(chrome, jobs):
    """Renders each (svg, width, height) job at its pixel size in one page."""
    placed = []
    x = y = shelf = 0
    page_width = 2400
    for svg, w, h in jobs:
        if x + w > page_width:
            x, y, shelf = 0, y + shelf + 4, 0
        placed.append((svg, x, y, w, h))
        x += w + 4
        shelf = max(shelf, h)
    page_height = y + shelf
    imgs = ''.join(
        f'<img style="position:absolute;left:{x}px;top:{y}px;width:{w}px;'
        f'height:{h}px" src="data:image/svg+xml;base64,'
        f'{base64.b64encode(svg.encode()).decode()}">'
        for svg, x, y, w, h in placed)
    with tempfile.TemporaryDirectory() as tmp:
        page = Path(tmp) / 'page.html'
        page.write_text(f'<!DOCTYPE html><html><body style="margin:0;'
                        f'background:transparent">{imgs}</body></html>',
                        encoding='utf-8')
        shot = Path(tmp) / 'shot.png'
        subprocess.run([
            str(chrome), '--headless', f'--user-data-dir={tmp}/profile',
            '--force-device-scale-factor=1', '--hide-scrollbars',
            '--default-background-color=00000000', '--disable-gpu',
            f'--window-size={page_width},{page_height}',
            f'--screenshot={shot}', page.as_uri()
        ], check=True, capture_output=True, timeout=120)
        sheet = Image.open(shot).convert('RGBA')
        sheet.load()
    return [sheet.crop((x, y, x + w, y + h)) for _, x, y, w, h in placed]


# -- Chromium vector icons ----------------------------------------------------

def _tokens(d):
    return re.findall(r'[A-Za-z]|-?(?:\d+\.?\d*|\.\d+)(?:e-?\d+)?', d)


def path_to_icon(d, transform):
    """Converts SVG path data to .icon commands with absolute coordinates.

    `transform` maps a point; it must be a uniform scale and translation, which
    keeps arcs as arcs."""
    out = []
    tokens = _tokens(d)
    i = 0
    cmd = None
    cur = start = (0.0, 0.0)
    scale = math.dist(transform((0, 0)), transform((1, 0)))

    def num():
        nonlocal i
        value = float(tokens[i])
        i += 1
        return value

    def pt(x, y, relative):
        return (cur[0] + x, cur[1] + y) if relative else (x, y)

    while i < len(tokens):
        if re.fullmatch('[A-Za-z]', tokens[i]):
            cmd = tokens[i]
            i += 1
        rel = cmd.islower()
        c = cmd.upper()
        if c == 'Z':
            out.append(('CLOSE',))
            cur = start
            continue
        if c == 'M':
            cur = start = pt(num(), num(), rel)
            out.append(('MOVE_TO', *transform(cur)))
            cmd = 'l' if rel else 'L'
        elif c == 'L':
            cur = pt(num(), num(), rel)
            out.append(('LINE_TO', *transform(cur)))
        elif c == 'H':
            x = num()
            cur = (cur[0] + x if rel else x, cur[1])
            out.append(('LINE_TO', *transform(cur)))
        elif c == 'V':
            y = num()
            cur = (cur[0], cur[1] + y if rel else y)
            out.append(('LINE_TO', *transform(cur)))
        elif c == 'C':
            p1 = pt(num(), num(), rel)
            p2 = pt(num(), num(), rel)
            p3 = pt(num(), num(), rel)
            out.append(('CUBIC_TO', *transform(p1), *transform(p2), *transform(p3)))
            cur = p3
        elif c == 'A':
            rx, ry, angle, large, sweep = num(), num(), num(), num(), num()
            cur = pt(num(), num(), rel)
            out.append(('ARC_TO', rx * scale, ry * scale, angle, int(large), int(sweep),
                        *transform(cur)))
        else:
            raise ValueError(f'unsupported path command {cmd}')
    return out


def _fmt(value):
    if isinstance(value, int):
        return str(value)
    value = round(value, 2)
    return str(int(value)) if value == int(value) else f'{value:g}f'


def write_icon(path, canvas, paths):
    """Writes an .icon file; `paths` is a list of (argb or None, commands)."""
    lines = [
        '// You can use, redistribute, and/or modify this source code under',
        '// the terms of the GPL-3.0 license that can be found in the LICENSE file.',
        '// Generated by rime/devutils/render_branding.py.', '',
        f'CANVAS_DIMENSIONS, {canvas},'
    ]
    for index, (argb, commands) in enumerate(paths):
        if index:
            lines.append('NEW_PATH,')
        if argb:
            lines.append('PATH_COLOR_ARGB, ' + ', '.join(f'0x{c:02X}' for c in argb) + ',')
        # The mark's outlines overlap, which the default even-odd rule would cut out.
        lines.append('FILL_RULE_NONZERO,')
        for command in commands:
            lines.append(', '.join([command[0], *(_fmt(v) for v in command[1:])]) + ',')
    lines[-1] = lines[-1].rstrip(',')
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(('\n'.join(lines) + '\n').encode())


# -- Composites ---------------------------------------------------------------

def wordmark_svg(logo, color):
    """The mark and the name, on the 140 x 32 canvas of Helium's wordmark."""
    # The name sits where Helium's does: starting at 43, with its baseline at
    # 27 and capitals 22 pixels tall.
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 140 32">'
            f'<svg x="3" y="2" width="28" height="28" viewBox="{logo.mark_box_str()}">'
            f'{logo._mark(color)}</svg>'
            f'<text x="43" y="27" fill="{color}" font-size="31.5" font-weight="600" '
            'font-family="Segoe UI Variable Display, Segoe UI, sans-serif">Rime</text>'
            '</svg>')


def make_document(icon):
    """Puts `icon` on Helium's document page in place of Helium's logo."""
    page = Image.open(HELIUM_BRANDING / 'app_icon' / 'file.png').convert('RGBA')
    # Helium's logo is the saturated blue tile; find and erase it, filling each
    # row from the page on either side.
    px = page.load()
    blue = [(x, y) for y in range(page.height) for x in range(page.width)
            if px[x, y][2] - px[x, y][0] > 80 and px[x, y][3] > 200]
    left = min(x for x, _ in blue) - 3
    right = max(x for x, _ in blue) + 3
    top = min(y for _, y in blue) - 3
    bottom = max(y for _, y in blue) + 3
    for y in range(top, bottom + 1):
        a, b = px[left, y], px[right, y]
        for x in range(left, right + 1):
            t = (x - left) / (right - left)
            px[x, y] = tuple(round(a[k] + (b[k] - a[k]) * t) for k in range(4))
    size = right - left
    page.alpha_composite(icon.resize((size, size), Image.LANCZOS), (left, top))
    return page


def save_ico(path, images):
    images = sorted(images, key=lambda im: im.width)
    path.parent.mkdir(parents=True, exist_ok=True)
    images[-1].save(path, format='ICO', sizes=[im.size for im in images],
                    append_images=images[:-1])


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--chrome', type=Path, default=DEFAULT_CHROME)
    args = parser.parse_args()

    logo = Logo(LOGO_SVG, APP_ICON_SVG, FLAT_ICON_SVG)

    app = logo.color_svg(APP_MARGIN)
    full = logo.color_svg()
    # Windows Start tiles show the logo small on a colored square.
    tile = logo.color_svg(margin=0.75)
    mark = logo.logo_svg()

    jobs = {}
    for size in (16, 24, 32, 48, 64, 128, 256):
        jobs[f'product_icon/{size}x{size}.png'] = (app, size, size)
    for size in ICO_SIZES:
        jobs[f'ico/app_{size}.png'] = (app, size, size)
    jobs['raw.png'] = (app, 1024, 1024)
    jobs['document_source.png'] = (full, 512, 512)
    jobs['favicon_product_16.png'] = (logo.glyph_svg(), 16, 16)
    jobs['favicon_product_32.png'] = (logo.glyph_svg(), 32, 32)
    jobs['onboarding_favicon.png'] = (mark, 128, 128)
    jobs['tiles/Logo.png'] = (tile, 600, 600)
    jobs['tiles/SmallLogo.png'] = (tile, 176, 176)
    jobs['product_logo_22_mono.png'] = (logo.glyph_svg(MONO_GREY), 22, 22)
    # The new tab page's tab icon, which the tab recolors to its text color.
    # 13 px of 16, a little under the other tab icons, which fill theirs.
    jobs['favicon_ntp_16.png'] = (logo.glyph_svg(MONO_GREY, NTP_SCALE), 16, 16)
    jobs['favicon_ntp_32.png'] = (logo.glyph_svg(MONO_GREY, NTP_SCALE), 32, 32)
    for suffix, color in (('', '#000'), ('_white', '#fff')):
        for scale, helium_suffix in ((1, ''), (2, '_200')):
            jobs[f'product_logo{suffix}{helium_suffix}.png'] = (
                wordmark_svg(logo, color), 140 * scale, 32 * scale)

    images = dict(zip(jobs, rasterize(args.chrome, list(jobs.values()))))

    generated = OUT / 'generated'
    generated.mkdir(parents=True, exist_ok=True)
    for old in generated.iterdir():
        if old.is_dir():
            shutil.rmtree(old)
        else:
            old.unlink()

    def save(name, image):
        target = generated / name
        target.parent.mkdir(parents=True, exist_ok=True)
        image.save(target, optimize=True)

    for name in ('raw.png', 'favicon_product_16.png', 'favicon_product_32.png',
                 'onboarding_favicon.png', 'tiles/Logo.png', 'tiles/SmallLogo.png',
                 'product_logo_22_mono.png', 'favicon_ntp_16.png',
                 'favicon_ntp_32.png'):
        save(name, images[name])
    for size in (16, 24, 32, 48, 64, 128, 256):
        name = f'product_icon/{size}x{size}.png'
        save(name, images[name])

    save_ico(generated / 'app.ico', [images[f'ico/app_{s}.png'] for s in ICO_SIZES])
    document = make_document(images['document_source.png'])
    save('document.png', document)
    # The page's details don't survive below 32 pixels, so small sizes show
    # the app icon, as Windows does for most apps' documents.
    save_ico(generated / 'document.ico',
             [document.resize((s, s), Image.LANCZOS) if s >= 32 else images[f'ico/app_{s}.png']
              for s in ICO_SIZES])

    for suffix in ('', '_white'):
        for helium_suffix in ('', '_200'):
            name = f'product_logo{suffix}{helium_suffix}.png'
            save(name, images[name])

    (generated / 'product_logo.svg').write_bytes((full + '\n').encode())

    # Vector icons. The monochrome one fills a 56 unit canvas like Helium's,
    # and takes its color from where it's drawn.
    low = logo.size / 2 - logo.mark_half
    s = 54 / (2 * logo.mark_half)
    mono = [(None, [c for d in logo.mark_ds for c in path_to_icon(
        d, lambda p: ((p[0] - low) * s + 1, (p[1] - low) * s + 1))])]
    write_icon(generated / 'product_logo.icon', 56, mono)
    k = 256 / logo.size

    def argb(color):
        return (0xFF, *(int(color[i:i + 2], 16) for i in (1, 3, 5)))

    color = [
        (argb(logo.tile_color), path_to_icon(logo.tile_d, lambda p: (p[0] * k, p[1] * k))),
        (argb(logo.glyph_color), [c for d in logo.mark_ds for c in path_to_icon(
            d, lambda p: (p[0] * k, p[1] * k))]),
    ]
    write_icon(generated / 'product_logo_color.icon', 256, color)

    print('Inline mark for RimeLogo.svelte, branding.patch and new-tab-page.patch '
          '(viewBox 0 0 100 100):')
    print(logo.small_d())
    print(f'Wrote {sum(1 for _ in generated.rglob("*") if _.is_file())} files to {generated}')


if __name__ == '__main__':
    main()
