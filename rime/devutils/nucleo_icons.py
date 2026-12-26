#!/usr/bin/env python3
# Copies the Nucleo icons (https://nucleoapp.com, a licensed pack) that Rime
# uses out of a Zen Browser checkout, so the whole pack never has to be
# imported. Zen ships the Nucleo icons it uses in
# src/browser/themes/shared/zen-icons/nucleo; Rime takes the subset that
# stands in for its Lunicons icons (see lunicons_icons.py).
#
# Nucleo's notice: "Redistribution is not permitted. Use in source and binary
# forms, with or without modification, is permitted only if you possess a
# Nucleo license." Rime's owner holds a license. Like the raw Lunicons SVGs,
# the raw Nucleo SVGs stay out of git, in build/nucleo.
#
# Zen's Nucleo SVGs differ from Lunicons': most are filled outlines on an 18
# unit grid, a few are 1.5 unit strokes, and some mix the two.
# lunicons_icons.py draws each one at Rime's stroke weight (nucleo_outline()).
#
# Usage:
#   python -P nucleo_icons.py [--zen reference/zen/repo]

import argparse
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT_DIR = ROOT / 'build' / 'nucleo'
ZEN_ICONS = Path('src') / 'browser' / 'themes' / 'shared' / 'zen-icons' / 'nucleo'

# Lunicons icon Rime uses -> Zen's Nucleo icon that means the same. Outline
# icons only (Zen's *-fill and the solid media icons are left out, by Rime's
# outline-only rule). Lunicons icons missing here have no Nucleo icon in Zen.
LUNICONS_TO_NUCLEO = {
    'chevron-left': 'arrow-left', 'chevron-right': 'arrow-right',
    'chevron-down': 'arrow-down', 'chevron-up': 'arrow-up',
    'chevrons-right': 'chevron',
    'arrow-left': 'back', 'arrow-right': 'forward',
    'refresh': 'reload', 'rotate-ccw': 'arrow-rotate-anticlockwise',
    'undo': 'u-turn-to-left', 'x': 'close', 'plus': 'plus', 'minus': 'unpin',
    'search': 'search-glass', 'search-text': 'search-page',
    'sidebar': 'sidebar', 'sidebar-right': 'sidebar-right',
    'more-horizontal': 'menu', 'widget': 'customize',
    'bookmark': 'bookmark-hollow', 'link': 'link',
    'history': 'history', 'home': 'home', 'settings-2': 'settings',
    'printer': 'print', 'zoom-out': 'zoom-out', 'fullscreen': 'fullscreen',
    'scissors': 'edit-cut', 'clipboard': 'edit-paste', 'copy': 'edit-copy',
    'trash': 'trash', 'code': 'developer', 'download': 'downloads',
    'edit': 'edit-theme', 'incognito': 'private-window', 'info': 'info',
    'help-circle': 'help', 'alert-triangle': 'security-broken',
    'lock': 'security', 'lock-open': 'security-warning',
    'shield': 'tracking-protection', 'sliders': 'sliders', 'globe': 'network',
    'mic': 'microphone', 'mic-off': 'microphone-blocked', 'map-pin': 'geo',
    'bell': 'desktop-notification', 'bell-off': 'desktop-notification-blocked',
    'screen-share': 'screen',
    'key': 'passwords', 'folder': 'folder', 'folder-open': 'folder',
    'mail': 'mail', 'lightbulb': 'lightbulb', 'save': 'save', 'share': 'share',
    'palette': 'palette', 'translate': 'translations', 'window': 'window',
    'tabs': 'tab', 'layout-columns': 'split',
    'file': 'page-portrait', 'file-text': 'reader-mode',
    'book-open': 'reader-mode', 'screenshot': 'screenshot', 'bolt': 'bolt',
    'cast': 'send-to-device', 'pin': 'pin', 'check': 'check', 'image': 'canvas',
    'target': 'inspector', 'web-page': 'permissions',
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--zen', type=Path, default=ROOT / 'reference' / 'zen' / 'repo',
                        help='a Zen Browser (zen-browser/desktop) checkout')
    args = parser.parse_args()
    src = args.zen / ZEN_ICONS
    if not src.is_dir():
        sys.exit('error: no Nucleo icons at %s' % src)
    names = sorted(set(LUNICONS_TO_NUCLEO.values()))
    missing = [n for n in names if not (src / (n + '.svg')).is_file()]
    if missing:
        sys.exit('error: Zen has no %s' % ', '.join(missing))
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    for old in OUT_DIR.glob('*.svg'):
        if old.stem not in names:
            old.unlink()  # No longer mapped.
    for name in names:
        shutil.copyfile(src / (name + '.svg'), OUT_DIR / (name + '.svg'))
    print('copied %d of Zen\'s %d Nucleo icons to %s'
          % (len(names), len(list(src.glob('*.svg'))), OUT_DIR))


if __name__ == '__main__':
    main()
