# Rime brand: soft crystal

The Rime mark is a six-armed ice crystal with crystal-cut tips and softly rounded corners.

## Files

| File | Use |
| --- | --- |
| `app-icon.svg` | Main app icon. Rounded square with a navy gradient (`#173A4C` to `#08161E`), mark in white fading to ice blue (`#FFFFFF` to `#D3EAF2`), faint hairline edge. 1024 × 1024. |
| `app-icon-teal.svg` | Same icon on a teal gradient (`#3597B8` to `#1D6B88`). |
| `app-icon-flat.svg` | Flat version: pure white mark on a solid brand teal `#2A84A4` square, no gradients. |
| `app-icon-flat-1024.png` | 1024 px render of the flat icon. |
| `app-icon-1024.png`, `app-icon-teal-1024.png` | 1024 px renders of the two icons, transparent outside the square. |
| `logo.svg` | The mark alone in brand teal `#2A84A4`, flat, transparent background. |
| `logo-white.svg`, `logo-dark.svg` | The mark alone in white and in near-black `#0B1F2A`, for dark and light backgrounds. |
| `logo-frost.svg` | The mark in a frosted ice gradient (`#EAF7FC` to `#8EC9DD`), for dark glass. The new tab page uses it, and a deeper version (`#8CCBE0` to `#2A84A4`) on light windows. |

Brand color: `#2A84A4`. All SVGs use a 1024 × 1024 viewBox and plain paths, so they scale cleanly.

## Prompt for the rebranding agent

> Rebrand this Helium fork as **Rime** using the files in `resources/branding/`. Replace every Helium icon the
> Windows build and installer use with the Rime icon (`app-icon.svg`, or `app-icon-1024.png` as the
> raster source). Today `resources/generate_resources.txt` builds `generated/app.ico` and
> `generated/document.ico` from `helium-chromium/resources/branding/app_icon/raw.png` and `file.png`,
> and `resources/platform_resources.txt` copies them over Chromium's `chrome/app/theme/chromium/win/`
> icons. Point those at Rime's files instead, generate `.ico` files with 16, 24, 32, 48, 64, 128 and
> 256 px sizes, and use the same `.ico` for the installer (`ICON_FILE` in `installer/helium.nsi`).
> Use `logo.svg` / `logo-white.svg` anywhere the UI shows the Helium logo. Don't edit files inside
> the `helium-chromium` submodule; override them from this repo instead.
