# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.
"""Puts Rime's Fluent icons over Chromium's own in a fresh source tree.

fluent_icons.py --icon-files writes .icon files under rime/chromium that
replace Chromium's. Mounting rime/chromium refuses to overwrite a file the
tree already has, so a release build copies these over first. Mounting then
finds them matching and leaves them be. Only .icon files are replaced, so any
other clash with the tree is still reported.
"""

import shutil
from pathlib import Path

SOURCES_DIR = Path(__file__).resolve().parents[1] / 'chromium'


def replace_upstream_icons(tree):
    """Copies Rime's .icon files over differing ones in tree. Returns the count."""
    replaced = 0
    for source in SOURCES_DIR.rglob('*.icon'):
        target = Path(tree) / source.relative_to(SOURCES_DIR)
        if target.is_file() and not target.is_symlink() and \
                target.read_bytes() != source.read_bytes():
            shutil.copyfile(source, target)
            replaced += 1
    return replaced
