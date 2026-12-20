# Rime

Rime is [Helium](https://github.com/imputnet/helium) for Windows with the look and workflow of
[Zen](https://github.com/zen-browser/desktop): tabs in a sidebar, web pages on a floating card,
and a translucent acrylic window on Windows 11. Helium updates still merge in automatically.

## How Rime sits on top of Helium

Everything Rime adds lives in [`rime/`](.), so merges from upstream
[helium-windows](https://github.com/imputnet/helium-windows) don't conflict with it:

- `rime/patches/series` is applied after Helium's and the Windows patches.
- `rime/chromium/` holds Rime's new source files, which are copied into the tree before its
  patches apply, the same way Helium does with `helium-chromium/chromium/`.
- `rime/resources/` holds Rime's branding. `rime_resources.txt` lists where each file goes, and
  it is copied over Helium's resources.
- `scripts/source.py`, `dev.py` and `build.py` each have a line or two that hook this in.

What Rime changes:

| | |
|---|---|
| Acrylic window | On Windows 11 22H2 and later, browser windows have an acrylic background behind the sidebar and toolbar, tinted with the theme color. This builds on Helium's "native frame materials" support, which was macOS only. Turn it off with *Settings > Appearance > Translucent window*, or choose Mica or Mica Alt in `chrome://flags/#window-backdrop`. Custom themes with images use Chrome's opaque frame, so they don't get it. |
| Sidebar by default | New profiles start with Helium's vertical layout. Compact mode is Helium's "zen mode" layout. |
| Brighter chips | On the acrylic window, the address bar, the selected tab and pinned tabs are translucent white, a step brighter than the material behind them, as in Arc. Pinned tabs keep a faint background so they read as buttons. |
| Copy link button | A chain button at the right end of the address bar copies the page's URL. It hides while you type. |
| Floating address bar | As in [Zen](https://docs.zen-browser.app/user-manual/urlbar), the New Tab button and Ctrl+T open the address bar over the current page instead of opening a blank tab; what you pick opens in a new tab. Ctrl+L floats it too. Escape or clicking the page closes it, and text you typed stays for next time. *Settings > Appearance > Layout > Floating address bar* chooses when it floats: when opened from New Tab or the keyboard (the default), always (also when clicked), or never. |
| Pinned tiles | Pinned tabs are a grid of tiles above the tab list, like Zen's Essentials and Dia's pinned row: 42 pixels tall in the expanded sidebar, square when it's collapsed, with gaps between them and a hairline edge on each instead of an outline around the group. |
| Faded favicons | Only tabs with no page loaded fade their icon: discarded or hibernated tabs, and restored tabs you haven't opened yet. The tab you're on never fades. |
| Branding | Rime's frost icon, from [`assets/rime-icon-flat.svg`](../assets/rime-icon-flat.svg), replaces Helium's asterisk everywhere Helium puts it: the app, document and PDF icons, Start tiles, the window and taskbar, the logos on browser pages, the browser's own vector icons and the welcome page. Each bitmap is rendered from the SVG at its exact size rather than scaled down from a big one. At 22 pixels and below, the chevrons are drawn as plain arms, which keeps them from blurring together. |

### Staying up to date with Helium

[`rime-sync.yml`](../.github/workflows/rime-sync.yml) runs every six hours. When helium-windows has
moved, it merges it, then runs [`rime/devutils/check_patches.py`](devutils/check_patches.py),
which extracts just the files the patches touch from the Chromium tarball and applies every
series in build order. If all of it applies, the merge goes straight to `main`. If the merge
conflicts or a Rime patch no longer applies, it opens a pull request with the failing patch instead.

Builds still need the Windows build workflow or a local `python build.py`. Helium's own updater
is only built in when its signing key is set, so Rime builds never update themselves to Helium.

### Changing Rime's patches

Run `he setup` as in the [main README](../README.md#developer-info); it applies Rime's series after quilt applies Helium's. Rime's patches
aren't in quilt's series, so to change one, edit the tree, then regenerate it with `diff -u`
against the file from a fresh `he setup`, keeping the `a/` and `b/` prefixes.

### Changing the icon

Edit `assets/rime-icon-flat.svg`, then run `python rime/devutils/render_branding.py` with a
built `chrome.exe` (it renders with headless Chrome) and commit `rime/resources/generated/`.
The next `he setup` or build copies it into the tree.
