// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_FRAME_CHIP_COLORS_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_FRAME_CHIP_COLORS_H_

#include "third_party/skia/include/core/SkColor.h"

namespace ui {
class ColorProvider;
}

namespace rime {

// Surfaces that sit on the translucent frame, from faintest to strongest.
enum class FrameChip {
  kPinnedTab,
  kPinnedTabHovered,
  kHoveredTab,
  kLocationBar,
  kLocationBarHovered,
  kSelectedTab,
};

// A translucent white that is a step brighter than the frame material behind
// it, like the URL bar and tabs in Arc, so these surfaces stand out from the
// sidebar without hiding the material.
SkColor GetFrameChipColor(const ui::ColorProvider& color_provider,
                          FrameChip chip);

// The fill of a tab in the sidebar: the selected tab is the brightest, and
// pinned tabs always show a faint chip so they read as buttons. `hover` is the
// hover animation's progress, from 0 to 1.
SkColor GetFrameTabColor(const ui::ColorProvider& color_provider,
                         bool active,
                         bool selected,
                         bool pinned,
                         float hover);

// The hairline inside a pinned tile or the active tab, as in Aside, which
// keeps them apart from each other and from the material. The active pinned
// tile's is a little stronger.
SkColor GetTabEdgeColor(const ui::ColorProvider& color_provider,
                        bool pinned,
                        bool active);

// The title color of a tab in the sidebar, as in Aside: the active tab is
// near white (near black on light frames) and the others are dimmer. Hovered
// tabs sit between the two.
SkColor GetFrameTabTitleColor(const ui::ColorProvider& color_provider,
                              bool active,
                              bool hovered);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_FRAME_CHIP_COLORS_H_
