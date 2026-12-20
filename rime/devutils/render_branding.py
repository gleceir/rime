#!/usr/bin/env python3
# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.
"""Renders Rime's branding from assets/rime-icon-flat.svg into rime/resources.

Every bitmap is rasterized from the SVG at its final pixel size, by a headless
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
SOURCE_SVG = ROOT / 'assets' / 'rime-icon-flat.svg'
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
# At or below this many pixels the glyph's chevrons blur together, so a
# simpler glyph with the same hexagon and six arms is drawn instead.
SMALL_SIZE = 22


class Logo:
    """The tile and glyph paths of the source SVG."""

    def __init__(self, svg_path):
        root = ET.parse(svg_path).getroot()
        tile = root.find(f'{SVG_NS}path')
        group = root.find(f'{SVG_NS}g')
        self.tile_color = tile.get('fill')
        self.tile_d = tile.get('d')
        self.glyph_ds = [p.get('d') for p in group.findall(f'{SVG_NS}path')]
        # The glyph is drawn in a 400 unit box placed with a uniform scale.
        match = re.fullmatch(r'translate\(([\d.]+) ([\d.]+)\) scale\(([\d.]+)\)',
                             group.get('transform'))
        tx, ty, s = (float(v) for v in match.groups())
        assert tx == ty, 'the glyph is expected to be centered'
        self.glyph_offset = tx
        self.glyph_scale = s
        self.size = float(root.get('width'))

    def _glyph(self, fill, small):
        """The glyph's markup in its 400 unit box."""
        if not small:
            paths = ''.join(f'<path d="{d}"/>' for d in self.glyph_ds)
            return f'<g fill="{fill}" fill-rule="evenodd">{paths}</g>'
        # A pointy-top hexagon with a round hole, and six arms along the
        # directions of the full glyph's chevrons.
        def polar(r, degrees):
            a = math.radians(degrees)
            return f'{200 + r * math.cos(a):.2f}', f'{200 + r * math.sin(a):.2f}'
        hexagon = ' '.join(','.join(polar(124, a)) for a in range(30, 390, 60))
        arms = ''.join('<line x1="200" y1="200" x2="{}" y2="{}"/>'.format(*polar(186, a))
                       for a in range(0, 360, 60))
        return (
            '<mask id="hole"><rect width="400" height="400" fill="#fff"/>'
            '<circle cx="200" cy="200" r="54" fill="#000"/></mask>'
            f'<g mask="url(#hole)"><g stroke="{fill}" stroke-width="44" '
            f'stroke-linecap="round">{arms}</g><polygon points="{hexagon}" '
            f'fill="{fill}" stroke="{fill}" stroke-width="24" '
            'stroke-linejoin="round"/></g>')

    def color_svg(self, margin=0.0, small=False):
        """The full icon, with `margin` of the size added around it."""
        pad = self.size * margin
        box = self.size + 2 * pad
        return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{-pad} {-pad} '
                f'{box} {box}"><path fill="{self.tile_color}" d="{self.tile_d}"/>'
                f'<g transform="translate({self.glyph_offset} {self.glyph_offset}) '
                f'scale({self.glyph_scale})">{self._glyph("#fff", small)}</g></svg>')

    def glyph_svg(self, fill, small=False):
        """The glyph alone in one color, for monochrome logos."""
        # The small glyph's round caps reach 8 units past its box.
        box = '-8 -8 416 416' if small else '9.34 9.34 381.32 381.32'
        return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{box}">'
                f'{self._glyph(fill, small)}</svg>')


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
        for command in commands:
            lines.append(', '.join([command[0], *(_fmt(v) for v in command[1:])]) + ',')
    lines[-1] = lines[-1].rstrip(',')
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text('\n'.join(lines) + '\n', encoding='utf-8')


# -- Composites ---------------------------------------------------------------

def replace_wordmark_glyph(source, glyph):
    """Swaps the logo at the left of a Helium wordmark for `glyph`."""
    image = Image.open(source).convert('RGBA')
    h = image.height
    # Helium's logo ends before 0.3 of the width, where the name begins.
    cut = int(image.width * 0.29)
    image.paste((0, 0, 0, 0), (0, 0, cut, h))
    image.alpha_composite(glyph, (round(h / 8), (h - glyph.height) // 2))
    return image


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

    logo = Logo(SOURCE_SVG)

    def app_at(size):
        return logo.color_svg(APP_MARGIN, small=size <= SMALL_SIZE)

    app = app_at(1024)
    flat = logo.color_svg()
    # Windows Start tiles show the logo small on a colored square.
    tile = logo.color_svg(margin=0.75)

    jobs = {}
    for size in (16, 24, 32, 48, 64, 128, 256):
        jobs[f'product_icon/{size}x{size}.png'] = (app_at(size), size, size)
    for size in ICO_SIZES:
        jobs[f'ico/app_{size}.png'] = (app_at(size), size, size)
    jobs['raw.png'] = (app, 1024, 1024)
    jobs['document_source.png'] = (flat, 512, 512)
    jobs['favicon_product_16.png'] = (logo.color_svg(small=True), 16, 16)
    jobs['favicon_product_32.png'] = (flat, 32, 32)
    jobs['onboarding_favicon.png'] = (flat, 128, 128)
    jobs['tiles/Logo.png'] = (tile, 600, 600)
    jobs['tiles/SmallLogo.png'] = (tile, 176, 176)
    jobs['product_logo_22_mono.png'] = (logo.glyph_svg(MONO_GREY, small=True), 22, 22)
    for scale in (1, 2):
        size = 27 * scale
        jobs[f'glyph_black_{scale}x.png'] = (logo.glyph_svg('#000'), size, size)
        jobs[f'glyph_white_{scale}x.png'] = (logo.glyph_svg('#fff'), size, size)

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
                 'product_logo_22_mono.png'):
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

    for suffix, color in (('', 'black'), ('_white', 'white')):
        for scale, helium_suffix in ((1, ''), (2, '_200')):
            save(f'product_logo{suffix}{helium_suffix}.png',
                 replace_wordmark_glyph(
                     HELIUM_BRANDING / f'product_logo{suffix}{helium_suffix}.png',
                     images[f'glyph_{color}_{scale}x.png']))

    (generated / 'product_logo.svg').write_text(flat + '\n', encoding='utf-8')

    # Vector icons. The monochrome one fills a 56 unit canvas like Helium's,
    # and takes its color from where it's drawn.
    s = 54 / 381.32
    mono = [(None, [c for d in logo.glyph_ds for c in path_to_icon(
        d, lambda p: ((p[0] - 9.34) * s + 1, (p[1] - 9.34) * s + 1))])]
    write_icon(generated / 'product_logo.icon', 56, mono)
    k = 256 / logo.size
    o, g = logo.glyph_offset, logo.glyph_scale
    tile_rgb = tuple(int(logo.tile_color[i:i + 2], 16) for i in (1, 3, 5))
    color = [
        ((0xFF, *tile_rgb), path_to_icon(logo.tile_d, lambda p: (p[0] * k, p[1] * k))),
        ((0xFF, 0xFF, 0xFF, 0xFF), [c for d in logo.glyph_ds for c in path_to_icon(
            d, lambda p: ((o + p[0] * g) * k, (o + p[1] * g) * k))]),
    ]
    write_icon(generated / 'product_logo_color.icon', 256, color)
    print(f'Wrote {sum(1 for _ in generated.rglob("*") if _.is_file())} files to {generated}')


if __name__ == '__main__':
    main()
