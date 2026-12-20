// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_PINNED_TILE_STYLE_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_PINNED_TILE_STYLE_H_

namespace rime {

// Pinned tabs are a grid of tiles above the tab list, like Zen's Essentials
// and Dia's pinned row: taller than a tab while the sidebar is expanded, with
// room between them and no outline around the group.
inline constexpr int kPinnedTileHeight = 42;
inline constexpr int kPinnedTileGap = 6;
inline constexpr int kPinnedTileCornerRadius = 10;

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_PINNED_TILE_STYLE_H_
