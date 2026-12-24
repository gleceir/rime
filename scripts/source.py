# Copyright 2025 The Helium Authors
# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.

# Copyright (c) 2019 The ungoogled-chromium Authors. All rights reserved.
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.
"""Preparing the Chromium source tree for a Helium build."""

import os
import subprocess
import sys

import domain_substitution
import downloads
import generate_resources
import helium_version
import i18n_apply
import name_substitution
import patches
import prune_binaries
import replace_resources
from _common import ENCODING, get_logger

from rime.utils import rime_icons, rime_names

from . import DOWNLOAD_CACHE, HELIUM_REPO, ROOT_DIR, SOURCE_TREE

_PATCH_BIN = SOURCE_TREE / 'third_party/git/usr/bin/patch.exe'

# Rime keeps its patches apart from Helium's so upstream merges don't conflict.
RIME_PATCHES = ROOT_DIR / 'rime' / 'patches'
RIME_RESOURCES = ROOT_DIR / 'rime' / 'resources'


def fetch(tarball, arm, extractors):
    """Download or clone Chromium and its dependencies into the source tree."""
    download_configs = [
        ROOT_DIR / 'downloads.ini',
        HELIUM_REPO / 'deps.ini',
    ]

    if tarball:
        download_configs = [
            HELIUM_REPO / 'downloads.ini',
            ROOT_DIR / 'downloads.x64.ini',
        ] + download_configs
    else:
        subprocess.run([
            sys.executable, str(HELIUM_REPO / 'utils' / 'clone.py'),
            '-o', str(SOURCE_TREE), '-p', 'win-arm64' if arm else 'win64',
        ], check=True)

    get_logger().info('Downloading required files...')
    download_info = downloads.DownloadInfo(download_configs)
    downloads.retrieve_downloads(download_info, DOWNLOAD_CACHE, None, True)

    try:
        downloads.check_downloads(download_info, DOWNLOAD_CACHE, None)
    except downloads.HashMismatchError as exc:
        get_logger().error('File checksum does not match: %s', exc)
        sys.exit(1)

    get_logger().info('Unpacking downloads...')
    downloads.unpack_downloads(download_info, DOWNLOAD_CACHE, None, SOURCE_TREE, extractors)


def prune():
    """Remove prebuilt binaries that the build does not need."""
    prune_binaries.prune_dirs(SOURCE_TREE, False, None, keep_build_dependencies=True)

    pruning_list = HELIUM_REPO / 'pruning.list'
    prune_list = tuple(filter(len, pruning_list.read_text(encoding=ENCODING).splitlines()))
    missing_files = prune_binaries.prune_files(
        SOURCE_TREE, prune_list, keep_build_dependencies=True)

    if missing_files:
        get_logger().info('Skipped %d pruning entries absent from this source tree',
                          len(missing_files))


def mount(symlink=True):
    """Link or copy the files in helium-chromium/chromium into the source tree."""
    command = [sys.executable, str(HELIUM_REPO / 'utils/mount.py'), 'mount']
    if symlink:
        command.append('--symlink')

    # Rime's patches also edit Helium's files, so those must be copies, not links.
    subprocess.run([*command, '-p', str(ROOT_DIR / 'patches'), '-p', str(RIME_PATCHES),
                    str(SOURCE_TREE)], check=True)
    subprocess.run([*command, '-d', str(RIME_PATCHES.parent / 'chromium'), '-p',
                    str(RIME_PATCHES), str(SOURCE_TREE)], check=True)


def apply_rime_patches():
    """Apply Rime's patches on a tree that quilt has applied the rest to."""
    patches.apply_patches(
        patches.generate_patches_from_series(RIME_PATCHES, resolve=True),
        SOURCE_TREE,
        patch_bin_path=_PATCH_BIN)


def apply_patches():
    """Apply the shared helium-chromium patches, the Windows ones, then Rime's."""
    for patches_dir in (HELIUM_REPO / 'patches', ROOT_DIR / 'patches', RIME_PATCHES):
        if patches_dir == RIME_PATCHES:
            # Rime's Fluent icons replace Chromium's, which mounting won't overwrite.
            get_logger().info('Replaced %d Chromium icons with Rime\'s',
                              rime_icons.replace_upstream_icons(SOURCE_TREE))
        patches.apply_patches(
            patches.generate_patches_from_series(patches_dir, resolve=True),
            SOURCE_TREE,
            patch_bin_path=_PATCH_BIN)


def substitute():
    """Substitute Google domains and Chromium names, then add translations."""
    domain_substitution.apply_substitution(
        HELIUM_REPO / 'domain_regex.list',
        HELIUM_REPO / 'domain_substitution.list',
        SOURCE_TREE,
        None)

    name_substitution.do_substitution(
        SOURCE_TREE,
        tarpath=None,
        workers=min(32, os.cpu_count()),
        dry_run=False)

    i18n_apply.apply_translations(SOURCE_TREE)
    # Then Helium becomes Rime, where it names the browser.
    rime_names.do_substitution(SOURCE_TREE)


def set_version():
    """Append Helium's version components to chrome/VERSION."""
    version_parts = helium_version.get_version_parts(HELIUM_REPO, ROOT_DIR)
    chrome_version_path = SOURCE_TREE / 'chrome' / 'VERSION'
    helium_version.check_existing_version(chrome_version_path)

    with open(chrome_version_path, 'a') as version_file:
        for name, version in version_parts.items():
            helium_version.append_version(version_file, name, version)


def copy_resources():
    """Generate and copy the Windows resources, then the shared ones."""
    for resources, listing in ((ROOT_DIR / 'resources', 'platform_resources.txt'),
                               (HELIUM_REPO / 'resources', 'helium_resources.txt')):
        generate_resources.generate_resources(resources / 'generate_resources.txt', resources)
        replace_resources.copy_resources(resources / listing, resources, SOURCE_TREE)
    # Rime's branding goes over both. It's rendered ahead of time.
    replace_resources.copy_resources(RIME_RESOURCES / 'rime_resources.txt', RIME_RESOURCES,
                                     SOURCE_TREE)
