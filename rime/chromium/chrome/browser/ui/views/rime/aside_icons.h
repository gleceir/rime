// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_ASIDE_ICONS_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_ASIDE_ICONS_H_

namespace gfx {
struct VectorIcon;
}

namespace rime {

// Thin-line icons drawn on a 20 DIP grid, so they stay sharp at the size the
// toolbar and sidebar draw them. The Material icons they replace are drawn on
// a 24 DIP grid and blur when scaled down at 100% display scale.
extern const gfx::VectorIcon kBackIcon;
extern const gfx::VectorIcon kForwardIcon;
extern const gfx::VectorIcon kReloadIcon;
extern const gfx::VectorIcon kStopIcon;
extern const gfx::VectorIcon kSearchIcon;
extern const gfx::VectorIcon kSidebarLeftIcon;
extern const gfx::VectorIcon kSidebarRightIcon;
extern const gfx::VectorIcon kMenuIcon;
extern const gfx::VectorIcon kAddIcon;

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_ASIDE_ICONS_H_
