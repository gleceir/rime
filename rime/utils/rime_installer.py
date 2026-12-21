# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.
"""Helium's installer script, with Rime's name on its pages.

The browser still installs to imput\\Helium, where Helium's install modes put
it, so only the name the installer shows changes.
"""

import re
from pathlib import Path


def nsi_script(helium_nsi, out_dir):
    """Writes Rime's copy of `helium_nsi` into `out_dir` and returns its path."""
    text = Path(helium_nsi).read_bytes().decode('utf-8')
    text, names = re.subn(r'^!define PRODUCT_NAME "Helium"$',
                          '!define PRODUCT_NAME "Rime"\n!define PRODUCT_PATH_NAME "Helium"',
                          text, flags=re.M)
    text, paths = re.subn(re.escape(r'${PRODUCT_COMPANY_PATH}\${PRODUCT_NAME}'),
                          lambda _: r'${PRODUCT_COMPANY_PATH}\${PRODUCT_PATH_NAME}', text)
    if names != 1 or not paths:
        raise ValueError(f'{helium_nsi} changed; update rime/utils/rime_installer.py')
    if re.search(r'\\\$\{PRODUCT_NAME\}\\', text):
        raise ValueError(f'{helium_nsi} has an install path rime_installer.py misses')
    out = Path(out_dir) / 'rime.nsi'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(text.encode('utf-8'))
    return out
