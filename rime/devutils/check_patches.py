#!/usr/bin/env python3
# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.
"""
Checks that Rime's patches still apply on top of Helium.

A full Chromium tree is far too big for a CI runner, so this extracts only
the files that the Helium, Windows and Rime patch series touch, mounts each
series' chromium/ directory, then applies every patch in build order. It
also checks that every file Rime's branding replaces is still there.
"""

import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parents[2]
HELIUM_REPO = ROOT_DIR / 'helium-chromium'
sys.path.insert(0, str(HELIUM_REPO / 'utils'))

import downloads  # pylint: disable=wrong-import-position
import patches  # pylint: disable=wrong-import-position
from mount import find_sources, source_files  # pylint: disable=wrong-import-position

# Unpacked into the tree before patching, like build.py does.
DEPS_INIS = (HELIUM_REPO / 'deps.ini', ROOT_DIR / 'downloads.ini')
SERIES_DIRS = (HELIUM_REPO / 'patches', ROOT_DIR / 'patches', ROOT_DIR / 'rime' / 'patches')
TARBALL_URL = 'https://tarballs.imput.net/chromium-{v}/chromium-{v}-{kind}.tar.zst'
_PATH_RE = re.compile(r'^(?:---|\+\+\+) [ab]/(\S+)', re.M)
RIME_RESOURCES = ROOT_DIR / 'rime' / 'resources' / 'rime_resources.txt'
# Resource manifests copied before Rime's, which may create files of their own.
UPSTREAM_RESOURCES = (ROOT_DIR / 'resources' / 'platform_resources.txt',
                      HELIUM_REPO / 'resources' / 'helium_resources.txt')


def series_patches(series_dir):
    return list(patches.generate_patches_from_series(series_dir, resolve=True))


def touched_paths():
    """Paths the patches read from the pristine tree."""
    provided = set()
    paths = set()
    for series_dir in SERIES_DIRS:
        sources = find_sources(series_dir)
        if sources:
            provided.update(source_files(sources))
        for patch in series_patches(series_dir):
            paths.update(_PATH_RE.findall(patch.read_text(encoding='utf-8', errors='replace')))
    return sorted(paths - provided - {'dev/null'})


def resource_targets(listing):
    """Files in the tree that a resource manifest writes."""
    targets = []
    for line in listing.read_text(encoding='utf-8').splitlines():
        line = line.strip()
        if line and not line.startswith('#'):
            targets.append(line.split()[1])
    return targets


def decompressor(tarball):
    """A command that writes the decompressed tarball to stdout."""
    if shutil.which('zstd'):
        return ['zstd', '-dc', str(tarball)]
    for sevenzip in (shutil.which('7z'), r'C:\Program Files\7-Zip\7z.exe'):
        if sevenzip and Path(sevenzip).exists():
            return [sevenzip, 'x', '-so', str(tarball)]
    sys.exit('error: needs zstd or 7-Zip to read the Chromium tarballs')


def extract(tarball, prefix, members, tree):
    """Extract members from a .tar.zst. Members a tarball lacks are fine:
    the other tarball has them, or a patch creates them."""
    # Relative paths, run from the tree: Git for Windows' tar can't parse C:\...
    listing = tree.parent / 'members.txt'
    with open(listing, 'w', encoding='utf-8', newline='\n') as listing_file:
        listing_file.write(''.join(f'{prefix}/{m}\n' for m in members))
    with subprocess.Popen(decompressor(tarball), stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL) as source:
        untar = subprocess.run(
            ['tar', '-x', '--strip-components=1', '-T', f'../{listing.name}'],
            cwd=tree, stdin=source.stdout, check=False, stderr=subprocess.PIPE, text=True)
    # tar exits with 2 for members this tarball lacks, which is expected.
    if source.returncode or 'Cannot open' in untar.stderr:
        sys.exit(f'error: could not extract {tarball}:\n{untar.stderr[-2000:]}')


def unpack_deps(members, cache, tree):
    """Unpack the dependency downloads that the patches change."""
    info = downloads.DownloadInfo(DEPS_INIS)
    needed = [
        name for name in info
        if any(m.startswith(Path(info[name].output_path).as_posix() + '/') for m in members)
    ]
    if needed:
        downloads.retrieve_downloads(info, cache, needed, False)
        downloads.check_downloads(info, cache, needed)
        downloads.unpack_downloads(info, cache, needed, tree)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cache', type=Path, default=ROOT_DIR / 'build' / 'check_cache',
                        help='Where to keep downloaded tarballs')
    args = parser.parse_args()

    version = (HELIUM_REPO / 'chromium_version.txt').read_text().strip()
    targets = resource_targets(RIME_RESOURCES)
    upstream_targets = {t for listing in UPSTREAM_RESOURCES for t in resource_targets(listing)}
    members = sorted(set(touched_paths()) | set(targets))
    print(f'Chromium {version}: {len(members)} files touched by patches and branding')

    with tempfile.TemporaryDirectory() as tmp:
        tree = Path(tmp) / 'src'
        tree.mkdir()
        args.cache.mkdir(parents=True, exist_ok=True)
        for kind in ('base', 'win-x64'):
            tarball = args.cache / f'chromium-{version}-{kind}.tar.zst'
            if not tarball.exists():
                url = TARBALL_URL.format(v=version, kind=kind)
                subprocess.run(['curl', '-fL', '--retry', '3', '-o', str(tarball), url],
                               check=True)
            extract(tarball, f'chromium-{version}', members, tree)

        if not (tree / 'chrome' / 'BUILD.gn').exists():
            sys.exit('error: extracted none of the files the patches need')
        unpack_deps(members, args.cache, tree)

        missing = [t for t in targets if not (tree / t).exists() and t not in upstream_targets]
        for target in missing:
            print(f'::error::{target}, which Rime\'s branding replaces, no longer exists')
        if missing:
            return 1

        for series_dir in SERIES_DIRS:
            try:
                patches.apply_patches(series_patches(series_dir), tree)
            except subprocess.CalledProcessError as error:
                failed = Path(error.cmd[error.cmd.index('-i') + 1])
                print(f'::error::{failed.relative_to(ROOT_DIR)} no longer applies')
                return 1
    print('All patches apply')
    return 0


if __name__ == '__main__':
    sys.exit(main())
