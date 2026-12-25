# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.
"""Copies the profile of a Rime that lived in Helium's folder to Rime's own.

Rime used to install to %LOCALAPPDATA%\\imput\\Helium, where Helium installs,
and keep its profile in the User Data folder there. It now installs to
%LOCALAPPDATA%\\Rime (install-identity.patch). Run this once, with the old Rime
closed and before the new one first starts, to bring your settings, tabs,
bookmarks, passwords and extensions with you:

    python rime/devutils/move_profile.py

It copies, so the old folder stays as it was until you delete it. It leaves out
caches, which the browser rebuilds. It won't overwrite a profile that is
already in the new place.
"""

import argparse
import os
import shutil
import sys
from pathlib import Path

LOCAL_APP_DATA = Path(os.environ.get('LOCALAPPDATA', ''))
OLD = LOCAL_APP_DATA / 'imput' / 'Helium' / 'User Data'
NEW = LOCAL_APP_DATA / 'Rime' / 'User Data'

# Rebuilt by the browser, or only meaningful to the running process.
SKIP = shutil.ignore_patterns(
    'lockfile', 'Last Browser', 'BrowserMetrics*', 'Crashpad', 'Cache', 'Code Cache',
    'GPUCache', 'GPUPersistentCache', 'ShaderCache', 'GrShaderCache', 'GraphiteDawnCache',
    'DawnGraphiteCache', 'DawnWebGPUCache', 'component_crx_cache', 'extensions_crx_cache')


def is_running(user_data):
    # The browser holds User Data\lockfile open with delete-on-close while it
    # runs, so the file is only there while some process uses the profile.
    return (user_data / 'lockfile').exists()


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('--from', dest='source', type=Path, default=OLD,
                        help=f'the old User Data folder (default: {OLD})')
    args = parser.parse_args()
    source = args.source.resolve()

    if not (source / 'Local State').is_file():
        sys.exit(f'No profile in {source}: nothing to copy.')
    if is_running(source):
        sys.exit(f'A browser is using {source}. Close it (and check the tray) and run this again.')
    if NEW.exists():
        sys.exit(f'{NEW} already exists, so Rime has already made a profile there. Move it '
                 'aside first if you want this copy instead.')

    # Copy beside the destination, then rename, so that an interrupted copy
    # never leaves a half profile for Rime to start with.
    partial = NEW.with_name(NEW.name + '.partial')
    if partial.exists():
        shutil.rmtree(partial)
    print(f'Copying {source}\n     to {NEW} ...')
    shutil.copytree(source, partial, ignore=SKIP, symlinks=True)
    partial.rename(NEW)
    print('Done. The old folder is unchanged; delete it once the new Rime has your settings.')


if __name__ == '__main__':
    main()
