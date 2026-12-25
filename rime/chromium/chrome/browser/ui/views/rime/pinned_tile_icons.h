// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_PINNED_TILE_ICONS_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_PINNED_TILE_ICONS_H_

namespace gfx {
struct VectorIcon;
}

namespace rime {

// The icons a pinned tile's favicon turns into while hovered, once the tile
// has left its pinned URL, on a 16 DIP canvas, the favicon's size. Generated
// by rime/devutils/lunicons_icons.py (PINNED_TILE_ICONS).

// Back to pinned page: Lunicons undo.
extern const gfx::VectorIcon kPinnedReturnIcon;

// Move to a new tab, shown while Ctrl is held: Lunicons external-link.
extern const gfx::VectorIcon kPinnedSeparateIcon;

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_PINNED_TILE_ICONS_H_
