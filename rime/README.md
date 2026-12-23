# Rime

Rime is [Helium](https://github.com/imputnet/helium) for Windows with the look of
[Aside](https://aside.com), minus its AI features: a full-height tab sidebar on a translucent
acrylic window, beside one panel that holds the toolbar and the page. Helium updates still merge
in automatically.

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
| Acrylic window | On Windows 11 22H2 and later, the window uses the same acrylic as Aside: a WinUI `DesktopAcrylicController` from the installed Windows App SDK runtime, with Aside's tint, under a light overlay. Without the runtime it falls back to the system acrylic. Turn it off with *Settings > Appearance > Translucent window*. Custom themes with images use Chrome's opaque frame, so they don't get it. |
| Sidebar by default | New profiles start with Helium's vertical layout. *Frameless mode* (*Settings > Layout*) is Helium's "zen mode", which hides the browser's controls until the pointer reaches the window's edge. |
| Full-height sidebar | As in Aside, the tab sidebar runs from the top of the window to the bottom. Its top row has the app menu on the left and tab search and the sidebar toggle on the right; the toggle hides the sidebar. The toolbar and the page beside it form one rounded card with a faint outline, set 4 pixels in from the window's edges so the acrylic shows around it. The toolbar holds the window buttons. In fullscreen the card fills the screen. |
| Hidden sidebar | As in Aside, the sidebar toggle hides the sidebar completely instead of shrinking it to icons. The card then fills the window, and a toggle button appears at the start of the toolbar. Moving the mouse to the window's left edge slides the sidebar out over the page; it hides again when the mouse leaves, unless one of its menus is open. |
| New tab row | The New Tab row sits under the pinned tiles, above the tab list, and stays there however many tabs are open. |
| Address suggestions | When you type in the address bar, it and the suggestions below it form one rounded panel in a tint of the page's color, with one line per suggestion: the page title, then its address. |
| Horizontal tabs | With tabs on top, the tab row sits on the acrylic window, as in Aside: pinned tabs as icons in one rounded group, flat tabs with the selected one as a lighter pill, and the app menu beside the window buttons. The row is 42 pixels tall, and tabs are 33 pixel pills 7 pixels apart; the selected one has a faint rim, a little brighter along its top, and a soft lit line just below it. The New Tab button is a dim plus that brightens over a faint rounded square on hover, and a tab shows its close button, a thin cross on a 24 pixel square, only while the pointer is over it. The toolbar and page form the same rounded card below it. |
| Two layouts | *Settings > Appearance > Layout* offers Horizontal and Vertical. Helium's Compact and Dynamic layouts are gone; windows set to them open in Horizontal. The toolbar customization panel lists only buttons that can appear in the current layout. |
| Page colors | The toolbar takes the color of the page below it (the page's theme color, or its background), and its icons and text switch between light and dark to stay readable. Incognito windows and high contrast keep the normal colors. |
| Adaptive dark mode | Off by default; turn it on in Settings → Appearance. Light websites are shown in dark colors, with a transform modeled on Safari's Adaptive Dark Mode. Websites that are already dark, photos and videos are not changed. It can follow the system theme or always be on. |
| Fluent icons | The toolbar and sidebar buttons use glyphs from Windows 11's Segoe Fluent Icons font, as Aside's do, converted to Chromium icons by `rime/devutils/fluent_icons.py`. The same script, run with `--icon-files`, replaces about 240 of Chromium's own icons (menus, page info and permissions, dialogs, media controls) with Fluent glyphs, as `.icon` files under `rime/chromium`. The font's outlines aren't licensed for redistribution, so these are for personal builds only. |
| Fonts | The browser's own UI uses Segoe UI Variable, as Aside's window chrome does; web pages keep Windows' system font. Rime's internal pages use Timeless Sans, Aside's page font, when it's installed: it's free from timeless.co, but its license doesn't allow bundling it, so it isn't in the repo. |
| Peek | Works like Zen's Glance. Alt-click a link to preview it in a card over the page; *Settings > Appearance > Open in Peek with* changes the key to Ctrl or Shift. In a pinned tab, a plain click on a link to another site opens Peek too. The page behind the card is dimmed and slightly blurred. Beside the card's top right corner are Close, *Open as Tab*, which moves the page into a tab after the current one without reloading, and *Split*, which puts it in a split view beside the current tab. Esc, a click outside the card or switching tabs also closes it. Inside Peek, links stay in the card and links that would open a new tab open in the background. With Peek off, or where it can't open, Alt-click downloads the link as in Chromium. Pages in Peek can't show alert boxes, permission prompts or a right-click menu until they're opened as a tab. Turn it off with *Settings > Appearance > Open links in Peek*. |
| Split view | In the page panel, as in [Dia](https://www.diabrowser.com/release-notes/smarter-splits), each page of a split is a card of its own with the panel's 8 pixel corners and no outline, set apart by 4 pixels of the window material and a soft shadow; on a light window a very faint line keeps a white page apart from the material. The toolbar heads the card of the page with focus and spans only that page. The other page's card has a header of the same height in its page's color, with a grip, the page's icon and title, and a close button that closes its tab; a click on it, or in the page, moves the focus and the toolbar there. The toolbar starts with the same grip. Drag a page by its grip and its card lifts, shrinking a little with a deeper shadow, and follows the pointer along the split. Its place shows the window material with a faint wash and rim, and leaves the window's buttons as they are. Drop it on the other page and the two cards glide into each other's places and swap; while it would, that page takes a faint veil, light on a dark page and dark on a light one. Drop it on the tab list, or well outside the pages, and the split comes apart: while it would, the card follows the pointer freely, shrinks to half and fades a little, with a "Separate views" label beside it that never covers it, and on the drop it shrinks away as the other page fills the panel. Let go anywhere else, or press Esc, and the card glides back to its place; a click on the grip without a drag moves the focus as the header does. The lift, the zones and the drops take 120 to 220 ms, and are instant when Windows' *Animation effects* are off. The window's buttons stay at the top right, over whichever card is there, and take that card's colors. With an infobar or the bookmarks bar showing, the toolbar spans both pages instead, as a card of its own above them. The divider is the gap between the pages, and takes the pointer 2 pixels over each page's edge beside the headers: with the pointer on it, a 2 by 28 pixel pill shows and stays while you drag, and when it has focus the arrow keys resize the pages. In the sidebar and the tab row, a split is one item: its halves are square where they meet, with a thin seam between them, and only the page with focus gets the selected tab's chip; the other half gets a fainter one. In fullscreen, a split looks as in Helium. The page for choosing the tab to put beside the current one has a title, and lists the tabs in a faint rounded box like the new tab page's, as 44 pixel rows with the tab's icon, title and address in teal, and rounded tints for hover and selection. Sizes and colors are in [`split_view_style.h`](chromium/chrome/browser/ui/views/rime/split_view_style.h). |
| Little Rime | Links opened from other apps open in their own small window, about 960 by 640 and centered, with one row of controls beside the window buttons, as in Little Zen: an *Open in Rime* button that moves the page into your main window without reloading, Back, and the site centered in a pill. The page sits in a rounded card, as in the main window. *New Little Rime* in the app menu opens an empty one. If Rime isn't running, the main window opens first. Little Rime windows aren't restored with the session. Turn it off with *Settings > Appearance > Open links from other apps in Little Rime*. |
| Address bar | The address bar has no box until you hover it. At rest it shows the site, then the page title in a dimmer color; the full address appears when you click it. |
| Brighter chips | On the acrylic window, the selected tab and pinned tabs are translucent white, a step brighter than the material behind them, as in Arc. |
| Copy link button | A chain button at the right end of the address bar copies the page's URL. It shows while the pointer is over the address bar, and hides while you type. |
| Bookmark button | The address bar's bookmark button is a ribbon, filled once the page is bookmarked, in the toolbar's icon color. It shows only while you're editing the address, or while its bubble is open. |
| Floating address bar | As in [Zen](https://docs.zen-browser.app/user-manual/urlbar), in the vertical layout the New Tab button and Ctrl+T open the address bar over the current page instead of opening a blank tab; what you pick opens in a new tab. In the horizontal layout they open the new tab page, unless *Floating address bar* is set to always or *Use the floating address bar for new tabs in the horizontal layout* is on, both in *Settings > Appearance > Layout*. Ctrl+L floats it too. Escape or clicking the page closes it, and text you typed stays for next time. The bar is the new tab page's search box lifted off the page: the same 48 pixel box with the same fill and faint outline over a dark acrylic (the page behind it blurred under the window acrylic's tint), with a soft drop shadow, as wide as the new tab page's box and a quarter of the way down the page. Its text is the box's size, with the icon and text in the same places. Empty, it names the search engine, dimmed; once suggestions show, the box grows down under them, so the box and the list are one translucent piece, and the suggestions look like the box's: 44 pixel rows inset from both sides, the selected one a rounded tint with no bar beside it, and addresses in Rime's teal. On a light theme the box is light, so its text stays readable. *Settings > Appearance > Layout > Floating address bar* chooses when it floats: when opened from New Tab or the keyboard (the default), always (also when clicked, and for new tabs in the horizontal layout), or never. The right end matches the left: the last icon is centered as far from the edge as the first. |
| Pinned tiles | Pinned tabs are a grid of tiles above the tab list, as in Aside: three to a row in the expanded sidebar, 40 pixels tall, with 6-pixel gaps. A last row with fewer tiles keeps the same tile width. In the collapsed sidebar they're square, one to a row. |
| Tab groups | In the expanded sidebar, a group's header is a row as tall as a tab: a chevron, a dot in the group's color, and the title, which is dim until the pointer is over it. The hovered header gets the same chip as a hovered tab. An untitled group shows how many tabs it has in place of a title, and a collapsed group with a title shows the count at the right end, where the ⋮ button appears on hover. An expanded group's header and tabs sit on one rounded card, faintly tinted in the group's color with a hairline of it, in place of Chrome's colored pill and the line beside the tabs. As in [Dia](https://www.diabrowser.com/release-notes/1-9-0-tab-groups), resting the pointer on a collapsed group's header for a moment opens a list of its tabs beside it. Clicking a tab switches to it and expands the group; middle-clicking closes it. The list closes when the pointer leaves both it and the header, and on Esc or a click elsewhere. In the sidebar it replaces Chrome's group hover card, and expanded groups show none. The code is in [`tab_group_rime_style.cc`](chromium/chrome/browser/ui/views/rime/tab_group_rime_style.cc) and [`tab_group_preview_bubble.cc`](chromium/chrome/browser/ui/views/rime/tab_group_preview_bubble.cc). With tabs on top, a group's header is a pill as tall as a tab's, faintly tinted in the group's color with a hairline of it, holding a dot in the color and the title; an untitled group's header is a square around the dot, and a collapsed group's shows its tab count after the title. An expanded group's header and tabs sit on one faint card of the group's color in place of Chrome's underline, and resting the pointer on a collapsed group's header lists its tabs below it, as in the sidebar. The horizontal code is in [`tab_group_horizontal_style.cc`](chromium/chrome/browser/ui/views/rime/tab_group_horizontal_style.cc). Groups in Chrome's focus mode look as before. |
| Saved groups | As in [Dia](https://www.diabrowser.com/release-notes/1-9-0-tab-groups), a closed tab group stays saved, and the expanded sidebar lists closed groups at its foot under a dim *Saved groups* header, newest first. Each row has a dot in the group's color, the title (or how many tabs it has, if untitled) and its tab count, and resting the pointer on one lists its tabs. Clicking a row reopens the group at the end of the tab strip and switches to its first tab; Ctrl-click or middle-click opens it in a new window, and its right-click menu can also delete it. The header's chevron folds the list away, and the list scrolls after six groups. *Close group* in a group's menu keeps it; *Delete group* removes it. Turn it off with *Settings > Tabs > Show saved groups in the sidebar*. The code is in [`saved_groups_shelf.cc`](chromium/chrome/browser/ui/views/rime/saved_groups_shelf.cc). |
| New tab page | As in Dia, the new tab page is see-through: the panel shows the window's acrylic, a step darker than the window around it, with no line under the toolbar. On it are Rime's mark in a frosted ice gradient (`resources/branding/logo-frost.svg`) and a search box that suggests like the address bar, and nothing else. The box names the default search engine and has no voice, Lens or AI buttons, and has focus when the page opens. The address bar in the toolbar is hidden on the new tab page, since the box is the place to type; it comes back when it gets focus (Ctrl+L with the floating bar off) and when the tab goes to another page. Without the acrylic, in split view, in incognito and in high contrast, the page sits on the browser's own page color instead. |
| Full-color favicons | Tab icons are always in full color, as in Aside, even for tabs that haven't loaded yet. Pages load with the tab's spinner; the address bar has no progress bar. |
| Branding | Rime's icon and mark, from [`resources/branding`](../resources/branding), replace Helium's everywhere Helium puts its own: the app, document and PDF icons, Start tiles, the window and taskbar, the logos on browser pages, the browser's own vector icons and the welcome page. The navy rounded-square app icon (`app-icon.svg`) is used where the whole tile shows, and its flat teal version (`app-icon-flat.svg`) for the color vector icon; the bare mark (`logo.svg`) is used for monochrome logos, vector icons and favicons. Each bitmap is rendered from the SVGs at its exact size rather than scaled down from a big one. The setup pages show the mark in frost, as on the new tab page, on a background and shimmer in Rime's teal (`#2A84A4`) in place of Helium's navy and blue. |
| Settings window | As in [Zen](https://zen-browser.app), *Settings* in the app menu and Ctrl+, open a window of its own with the settings most people change: General (default browser, startup, downloads, version and the update check), Appearance (light or dark, translucent window, adaptive dark mode, font size and zoom), Layout (horizontal or vertical, the sidebar, frameless mode, the address bar), Tabs, Links (Peek and Little Rime), Search and Advanced. Its sidebar sits on the window's acrylic, with a search box that finds settings in every pane, and the panes sit in a card like a page. It closes with the last of the profile's browser windows. Everything else is a link to the full settings page, which opens in a tab of the main window: privacy, Rime services, Password Manager, site settings, extensions and *All Settings*. It is a page of the settings WebUI, `chrome://settings/rime_window.html` ([`rime_window.ts`](chromium/chrome/browser/resources/settings/rime_window.ts) and [`rime_window_panes.ts`](chromium/chrome/browser/resources/settings/rime_window_panes.ts)), shown in a popup window without a toolbar ([`settings_window.cc`](chromium/chrome/browser/ui/rime/settings_window.cc)). Its icons are Segoe Fluent glyphs, written by `fluent_icons.py --settings-window`. The full settings page no longer shows settings that do nothing in Rime: Helium's rounded frame, which Rime's page card replaces, and expand on hover, since Rime's sidebar hides instead of collapsing. Options that only apply in some cases, such as the Peek key, show only then. |
| Name | The browser is called Rime: in the window title, the About page, settings, menus, the welcome pages, the installer and its shortcuts. See [Naming](#naming). |

### Staying up to date with Helium

[`rime-sync.yml`](../.github/workflows/rime-sync.yml) runs every six hours. When helium-windows has
moved, it merges it, then runs [`rime/devutils/check_patches.py`](devutils/check_patches.py),
which extracts just the files the patches touch from the Chromium tarball and applies every
series in build order. If all of it applies, the merge goes straight to `main`. If the merge
conflicts or a Rime patch no longer applies, it opens a pull request with the failing patch instead.

Rime has no public releases: build it yourself with `python build.py`, which makes an installer.

Helium's own updater is only built in when its signing key is set, so Rime builds never update
themselves to Helium. Instead, a `python build.py` build records the GitHub repository it was built
from (the `origin` remote) and the time of its commit
([`rime/utils/rime_build_info.py`](utils/rime_build_info.py) puts both in `args.gn`). A minute
after startup and every six hours, it asks GitHub whether that repository has newer commits, such
as a merge of a new Helium version. When it does, the app menu button gets a teal dot and the menu
starts with *Update available for Rime*, which opens the list of commits; pull them and build
again. The request carries only the repository's name and the commit time, both public, and no
cookies. It follows the *Allow automatic browser updates* switch in Rime services settings. Dev
builds (`build.py --dev`) and checkouts that aren't on GitHub never check.

### Changing Rime's patches

Run `he setup` as in the [main README](../README.md#developer-info); it applies Rime's series after quilt applies Helium's. Rime's patches
aren't in quilt's series, so to change one, edit the tree, then regenerate it with `diff -u`
against the file from a fresh `he setup`, keeping the `a/` and `b/` prefixes.

### Naming

Helium renames Chrome and Chromium to Helium in the browser's strings
(`helium-chromium/utils/name_substitution.py`). After it and Helium's
translations, [`rime/utils/rime_names.py`](utils/rime_names.py) renames that
Helium to Rime in every `.grd`, `.grdp` and `.xtb` file, and moves the
translations to the new message fingerprints. `scripts/source.py` runs it in a
build, and `he namesub`/`he nameunsub` run and undo it in a dev tree.

Helium stays where it names Helium's project rather than the browser: the
servers behind Rime services (extension proxy, bangs, filter lists, spell
check dictionaries, push server), Helium partners, search engines that Helium
reviewed, and the Helium Authors in copyright and company names. The services
themselves are called Rime services.

`BRANDING` (in `branding.patch`) sets the product name to Rime, which the
executables' version information shows. The installer gets Rime's name from
[`rime/utils/rime_installer.py`](utils/rime_installer.py), which writes a copy
of `installer/helium.nsi` with only the shown name changed.

These stay Helium so that existing installs and profiles keep working: the
install folder and user data (`%LOCALAPPDATA%\imput\Helium`), registry keys,
the AppUserModelID and ProgIDs (`chromium_install_modes.h`), the `helium://`
scheme, Helium's updater and servers, and `helium_*` files, flags and prefs.

### Changing the icon

Edit `resources/branding/app-icon.svg`, `app-icon-flat.svg` or `logo.svg` (all
three must draw the same mark), then run `python rime/devutils/render_branding.py` with a built
`chrome.exe` (it renders with headless Chrome; the wordmark's name is set in
Segoe UI Variable, so render on Windows 11) and commit
`rime/resources/generated/`. The next `he setup` or build copies it into the
tree. The mark is also inlined in `rime/chromium/.../RimeLogo.svelte`, in
`branding.patch` (`chrome-product` in `cr_elements/icons.html.ts`) and in
`new-tab-page.patch` (the new tab page's `app.html`); the script prints the
path to paste into all three.
