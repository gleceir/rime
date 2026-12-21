# Rime branding

| File | What it is |
| --- | --- |
| `logo.svg` | The mark on its own: a six-bar asterisk with crystal-cut tips, in `#2A84A4` on a transparent background. 100 × 100 viewBox. |
| `app_icon.svg` | The app icon: the mark in white on a flat `#2A84A4` rounded square. 1024 × 1024 viewBox, transparent outside the square. |

Brand color: `#2A84A4`. To recolor, change the `fill` values in the SVG.

## Where these are used

[`rime/devutils/render_branding.py`](../../rime/devutils/render_branding.py)
renders both files into `rime/resources/generated/`, and
`rime/resources/rime_resources.txt` copies the results over Helium's icons in
the source tree. `app_icon.svg` gives the app, document and installer icons, the
Start tiles and the full-color logos; `logo.svg` gives the monochrome logos, the
browser's vector icons, the favicons and the welcome page logo. See "Changing
the icon" in [`rime/README.md`](../../rime/README.md).
