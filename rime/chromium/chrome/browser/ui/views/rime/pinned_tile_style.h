// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_PINNED_TILE_STYLE_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_PINNED_TILE_STYLE_H_

namespace rime {

// Pinned tabs are a grid of tiles above the tab list, as in Aside: three to a
// row in the expanded sidebar, a little taller than a tab, with gaps between
// them. A last row with fewer tiles keeps the same tile width.
inline constexpr int kPinnedTileColumns = 3;
inline constexpr int kPinnedTileHeight = 40;
inline constexpr int kPinnedTileGap = 6;
inline constexpr int kPinnedTileCornerRadius = 8;

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_PINNED_TILE_STYLE_H_
