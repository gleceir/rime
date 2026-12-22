# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.
"""Tells a Rime build what it was built from, for its update check.

A release build (`python build.py`, not a dev build) records the time of the
commit it was built from and the GitHub repository it came from (the origin
remote). The update check (chrome/browser/ui/rime/update_check.cc) then looks
for newer commits on that repository's default branch, such as a merge of a
new Helium version, and says a newer Rime is ready to build. It reads only
the public repository and sends nothing about the user.

Dev builds, and builds from a checkout that isn't on GitHub, never check.
"""

import re
import subprocess
from pathlib import Path

_ROOT = Path(__file__).resolve().parents[2]
_GITHUB_REMOTE = re.compile(
    r'^(?:https://github\.com/|git@github\.com:)'
    r'([A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+?)(?:\.git)?/?$')


def _git(*args):
    try:
        return subprocess.run(['git', '-C', str(_ROOT), *args], capture_output=True,
                              text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return ''


def github_repo():
    """The origin remote's "owner/repo" on GitHub, or ''."""
    match = _GITHUB_REMOTE.match(_git('remote', 'get-url', 'origin'))
    return match.group(1) if match else ''


def commit_time():
    """The time of the checked-out commit, in seconds since 1970, or 0."""
    time = _git('log', '-1', '--format=%ct', 'HEAD')
    return int(time) if time.isdigit() else 0


def gn_args(dev):
    """args.gn lines for a release build, or none."""
    if dev:
        return ''
    repo = github_repo()
    time = commit_time()
    if not repo or time <= 0:
        return ''
    return f'rime_build_commit_time = {time}\nrime_build_repo = "{repo}"\n'
