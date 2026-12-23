// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_VIEW_STYLE_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_VIEW_STYLE_H_

#include <array>

#include "chrome/browser/ui/views/rime/aside_metrics.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/color_utils.h"

namespace rime {

// Split view in the page panel, as in Dia: each page is a card of its own on
// the window material, with no outline, set apart by the gap between the
// cards and a soft shadow. Beside a docked tab strip the toolbar heads the
// active page's card, and the other page's card has a slim header of its own.

// The window material between two split pages, and below the toolbar's card
// when the toolbar spans both pages: as much as shows around the page panel.
// The divider between the pages is this wide too, and holds the grab pill.
inline constexpr int kSplitPaneGap = 4;

// The divider takes pointer events this much over the edge of each page, so
// it is easy to grab although the gap is narrow. Over the page itself, the
// page takes the events, so this only widens it beside the header rows.
inline constexpr int kSplitDividerHitOutset = 2;

// A split page card's corners, the page panel's.
inline constexpr int kSplitPaneCornerRadius = kPagePanelCornerRadius;

// The divider's grab pill, which shows while the pointer is over the divider,
// while it is dragged and while it has focus.
inline constexpr int kSplitHandleThickness = 2;
inline constexpr int kSplitHandleLength = 28;

inline bool IsSplitFrameDark(const ui::ColorProvider& color_provider) {
  return color_utils::IsDark(color_provider.GetColor(ui::kColorFrameActive));
}

// A barely-there line just outside a split page on a light frame, which keeps
// a white page apart from the light material. None on a dark frame, where the
// shadow is enough.
inline SkColor GetSplitPaneEdgeColor(const ui::ColorProvider& color_provider) {
  return IsSplitFrameDark(color_provider) ? SK_ColorTRANSPARENT
                                          : SkColorSetA(SK_ColorBLACK, 0x0F);
}

// The two layers of a split page's shadow, a tight one and a soft one, as
// alpha of black. The active page's is a little stronger.
struct SplitPaneShadow {
  int y;
  int blur;
  SkAlpha alpha;
};
inline std::array<SplitPaneShadow, 2> GetSplitPaneShadows(
    const ui::ColorProvider& color_provider,
    bool active) {
  if (IsSplitFrameDark(color_provider)) {
    return {{{1, 2, static_cast<SkAlpha>(active ? 0x29 : 0x1F)},
             {3, 10, static_cast<SkAlpha>(active ? 0x24 : 0x1A)}}};
  }
  return {{{1, 2, static_cast<SkAlpha>(active ? 0x12 : 0x0D)},
           {3, 10, static_cast<SkAlpha>(active ? 0x14 : 0x0D)}}};
}

// The divider's grab pill, translucent white on a dark frame and a soft dark
// on a light one, so it reads on the material between the pages.
inline SkColor GetSplitHandleColor(const ui::ColorProvider& color_provider) {
  return IsSplitFrameDark(color_provider) ? SkColorSetA(SK_ColorWHITE, 0x80)
                                          : SkColorSetA(SK_ColorBLACK, 0x40);
}

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_VIEW_STYLE_H_
