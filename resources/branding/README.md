# Rime branding

| File | What it is |
| --- | --- |
| `logo.svg` | The mark on its own: a six-bar asterisk with crystal-cut tips, in `#2A84A4` on a transparent background. 100 × 100 viewBox. |
| `app_icon.svg` | The app icon: the mark in white on a flat `#2A84A4` rounded square. 1024 × 1024 viewBox, transparent outside the square. |

Brand color: `#2A84A4`. To recolor, change the `fill` values in the SVG.

## Where these are not wired in yet

The build still takes its icons from Helium. `resources/generate_resources.txt` turns
`helium-chromium/resources/branding/app_icon/raw.png` into `generated/app.ico`, and
`helium-chromium/resources/branding/app_icon/file.png` into `generated/document.ico`.
`resources/platform_resources.txt` then copies those `.ico` files over Chromium's
`chrome/app/theme/chromium/win/` icons.

To switch to Rime's icon, render `app_icon.svg` to PNG (at least 256 × 256),
and point those `generate_resources.txt` lines at the rendered files instead of
the Helium ones. The installer icon (`ICON_FILE` in `installer/helium.nsi`) needs
the same `.ico`.
