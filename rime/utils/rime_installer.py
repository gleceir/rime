# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.
"""Helium's installer script, made into Rime's.

Rime installs on its own, beside Helium: to %LOCALAPPDATA%\\Rime (or
Program Files\\Rime), with no company folder, as install-identity.patch sets
in chromium_install_modes.h. This copy of the script shows Rime's name, looks
for an install there, and unpacks into a temp folder of its own.
"""

import re
from pathlib import Path

# The app GUID in install-identity.patch.
RIME_GUID = '{038DBCD1-931E-4801-902A-4D395025E4FF}'


def _sub(pattern, replacement, text, *, count=None, flags=0):
    text, found = re.subn(pattern, lambda _: replacement, text, flags=flags)
    if not found or (count is not None and found != count):
        raise ValueError(f'installer/helium.nsi no longer has {pattern!r}; '
                         'update rime/utils/rime_installer.py')
    return text


def nsi_script(helium_nsi, out_dir):
    """Writes Rime's copy of `helium_nsi` into `out_dir` and returns its path."""
    text = Path(helium_nsi).read_bytes().decode('utf-8')
    text = _sub(r'^!define PRODUCT_NAME "Helium"$', '!define PRODUCT_NAME "Rime"', text,
                count=1, flags=re.M)
    text = _sub(r'^!define PRODUCT_GUID "\{[0-9A-F-]+\}"$',
                f'!define PRODUCT_GUID "{RIME_GUID}"', text, count=1, flags=re.M)
    # Rime has no company folder, so its paths are just ...\Rime\Application.
    text = _sub(re.escape(r'${PRODUCT_COMPANY_PATH}\${PRODUCT_NAME}'), r'${PRODUCT_NAME}', text)
    text = _sub(re.escape(r'$TEMP\helium_install'), r'$TEMP\rime_install', text)
    if 'PRODUCT_COMPANY_PATH}' in text or 'helium_install' in text:
        raise ValueError(f'{helium_nsi} has a path rime_installer.py misses')
    out = Path(out_dir) / 'rime.nsi'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(text.encode('utf-8'))
    return out
