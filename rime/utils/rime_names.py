#!/usr/bin/env python3
# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.
"""Names the browser Rime in its strings.

Runs after Helium's name substitution and translations, which have already
turned Chrome and Chromium into Helium. This turns that Helium into Rime in the
.grd and .grdp strings, and in their .xtb translations, whose fingerprints it
moves to the new text the same way Helium's does.

Helium stays where it names Helium's project rather than the browser: its
services and the servers behind them, its push server, its partners, its
authors. The helium:// scheme Helium shows for internal pages becomes rime://,
which the browser shows and opens (helium:// still opens too).

Usage: rime_names.py --sub|--unsub -t <tree> [--backup-path <tar>]
"""

import argparse
import io
import os
import re
import sys
import tarfile
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'helium-chromium' / 'utils'))

# pylint: disable=wrong-import-position
import name_substitution_utils as util

IGNORE_DIRS = ('.pc', 'chromeos', 'remoting', 'ash', 'testdata')

# "Helium" not followed or preceded by words that make it Helium's project.
_HELIUM = re.compile(
    r'(?<!development of )(?<!verified by )'
    r'\bHelium\b'
    r'(?!\s+(?:push server|servers|[Pp]artner|Authors|Web Push|[Ss]ervices?))')
# The scheme of internal pages, as in helium://settings.
_SCHEME = re.compile(r'\bhelium(?=://)')
# Any "Helium" in a translation, inflected or not, and the scheme.
_ANY_HELIUM = re.compile(r'\bHelium|\bhelium(?=://)')


def _renamed(word):
    return 'Rime' if word.startswith('H') else 'rime'


def replace_text(text):
    """The English text with Rime for Helium where it names the browser."""
    return _SCHEME.sub('rime', _HELIUM.sub('Rime', text))


def _text_slots(elem):
    """Yields (element, attribute) for each piece of text, in reading order."""
    yield elem, 'text'
    for child in elem:
        yield from _text_slots(child)
        yield child, 'tail'


def _choices(elem):
    """For each Helium in a message, in order, whether it becomes Rime."""
    choices = []
    for node, attr in _text_slots(elem):
        text = getattr(node, attr) or ''
        for match in _ANY_HELIUM.finditer(text):
            kept = (_HELIUM.match(text, match.start()) is None and
                    _SCHEME.match(text, match.start()) is None)
            choices.append(not kept)
    return choices


def _apply(elem, choices):
    """Replaces each Helium in `elem` whose choice is True."""
    index = 0

    def sub(match):
        nonlocal index
        rename = choices[index]
        index += 1
        return _renamed(match.group(0)) if rename else match.group(0)

    for node, attr in _text_slots(elem):
        text = getattr(node, attr)
        if text:
            setattr(node, attr, _ANY_HELIUM.sub(sub, text))


def replace_grit_tree(text):
    """Renames in a .grd or .grdp; returns (text, {old fp: (new fp, choices)})."""
    tree = util.xml.fromstring(text, util.get_parser())
    changes = {}
    for message in tree.findall('.//message'):
        choices = _choices(message)
        if not any(choices):
            continue
        old_fp = util.compute_fp(message)
        _apply(message, choices)
        changes[old_fp] = (util.compute_fp(message), choices)
    if not changes:
        return None, changes
    return util.xml.tostring(tree, encoding='unicode', xml_declaration=True), changes


def replace_xtb_tree(text, changes):
    """Moves the translations of renamed messages, renaming them too."""
    tree = util.xml.fromstring(text, util.get_parser())
    changed = False
    for translation in tree.findall('.//translation'):
        change = changes.get(translation.get('id'))
        if not change:
            continue
        new_fp, choices = change
        found = len(_choices(translation))
        if all(choices):
            _apply(translation, [True] * found)
        elif found == len(choices):
            # Same number of mentions: assume they come in the same order.
            _apply(translation, choices)
        # Otherwise the translation keeps its wording under the new id.
        translation.set('id', new_fp)
        changed = True
    if not changed:
        return None
    return util.xml.tostring(tree, encoding='unicode', xml_declaration=True)


def _files(tree, exts, skip):
    out = tree / 'out'
    for root, dirs, files in os.walk(tree):
        root = Path(root)
        if root == out or any(part in IGNORE_DIRS for part in root.relative_to(tree).parts):
            dirs[:] = []
            continue
        for name in files:
            if name.startswith('.') or name.rsplit('.', 1)[-1].lower() not in exts:
                continue
            path = root / name
            # Files linked in from helium-chromium/chromium or rime/chromium
            # are written through to the repo, so they are left alone.
            if path.is_symlink() or path.relative_to(tree).as_posix() in skip:
                continue
            yield path


def _read(path):
    return path.read_bytes().decode('utf-8')


def _write(path, original, text):
    text = text.replace('!!dollar-sign-literal!!', '&#36;')
    # ElementTree adds an XML declaration; files without one, such as the
    # onboarding strings, have parsers that don't expect one.
    if not original.lstrip().startswith('<?xml'):
        text = text.split('\n', 1)[1] if text.startswith('<?xml') else text
    if original.endswith('\n') and not text.endswith('\n'):
        text += '\n'
    path.write_bytes(text.encode('utf-8'))
    return path, original


def _grit_job(path):
    original = _read(path)
    text, changes = replace_grit_tree(original.replace('&#36;', '!!dollar-sign-literal!!'))
    if text is None:
        return None, {}
    return _write(path, original, text), changes


def _xtb_job(args):
    path, changes = args
    original = _read(path)
    text = replace_xtb_tree(original.replace('&#36;', '!!dollar-sign-literal!!'), changes)
    if text is None:
        return None
    return _write(path, original, text)


def do_substitution(tree, backup_path=None, workers=None, skip=()):
    """Renames Helium to Rime in every string file under `tree`."""
    tree = Path(tree)
    util.add_grit_to_path(tree)
    skip = set(skip)
    workers = workers or min(32, os.cpu_count())

    with ProcessPoolExecutor(max_workers=workers) as executor:
        results = list(executor.map(_grit_job, list(_files(tree, ('grd', 'grdp'), skip))))
    modified = [r for r, _ in results if r]
    changes = {}
    for _, change in results:
        changes.update(change)

    if changes:
        with ProcessPoolExecutor(max_workers=workers) as executor:
            xtbs = [(p, changes) for p in _files(tree, ('xtb', ), skip)]
            modified += [r for r in executor.map(_xtb_job, xtbs, chunksize=8) if r]

    if backup_path:
        with tarfile.open(str(backup_path), 'w') as tar:
            for path, original in modified:
                data = original.encode('utf-8')
                info = tarfile.TarInfo(path.relative_to(tree).as_posix())
                info.size = len(data)
                tar.addfile(info, io.BytesIO(data))
    print(f'Rime: renamed {len(changes)} strings in {len(modified)} files')


def undo_substitution(tree, backup_path):
    """Puts back the files that do_substitution() saved."""
    if not Path(backup_path).exists():
        print(f'Rime: no {backup_path}, so nothing to undo')
        return
    with tarfile.open(str(backup_path), 'r') as tar:
        tar.extractall(path=tree, filter='fully_trusted')
    Path(backup_path).unlink()


def _sanity():
    for source, expected in (
        ('Helium will fetch', 'Rime will fetch'),
        ("Helium's analysis", "Rime's analysis"),
        ('Allow connecting to Helium services', 'Allow connecting to Helium services'),
        ('Helium Services', 'Helium Services'),
        ('Needs Helium service', 'Needs Helium service'),
        ('the Helium push server', 'the Helium push server'),
        ('downloads from Helium servers.', 'downloads from Helium servers.'),
        ('Helium Partner', 'Helium Partner'),
        ('the development of Helium.', 'the development of Helium.'),
        ('The Helium Authors', 'The Helium Authors'),
        ('helium://settings', 'rime://settings'),
        ('Open helium://management in Helium', 'Open rime://management in Rime'),
        ('HeliumLogo', 'HeliumLogo'),
        ('About Helium', 'About Rime'),
    ):
        assert replace_text(source) == expected, (source, replace_text(source))


def main():
    _sanity()
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument('--sub', action='store_true')
    group.add_argument('--unsub', action='store_true')
    parser.add_argument('-t', dest='tree', type=Path, required=True)
    parser.add_argument('--backup-path', type=Path)
    parser.add_argument('--skip', action='append', default=[],
                        help='a tree-relative path to leave alone; repeatable')
    args = parser.parse_args()
    if args.unsub:
        if not args.backup_path:
            parser.error('--unsub needs --backup-path')
        undo_substitution(args.tree, args.backup_path)
    else:
        if args.backup_path and args.backup_path.exists():
            parser.error(f'{args.backup_path} exists; undo with --unsub first')
        do_substitution(args.tree, args.backup_path, skip=args.skip)


if __name__ == '__main__':
    main()
