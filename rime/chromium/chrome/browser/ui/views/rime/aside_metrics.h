// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_ASIDE_METRICS_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_ASIDE_METRICS_H_

namespace rime {

// Sizes of the Aside-style window: a full-height sidebar beside one panel that
// holds the toolbar and the page. The values every view shares (motion,
// elevation, corners, fills and type) are in rime_design.h.

// The corner of the page panel where it meets the sidebar.
inline constexpr int kPagePanelCornerRadius = 8;

// Space between the page panel and the window edges, where the window
// material shows through. There is none on the side that meets the sidebar.
inline constexpr int kPagePanelMargin = 4;

// The outline around the page panel, which is also the width of the divider
// between the toolbar and the page.
inline constexpr int kPagePanelBorderThickness = 1;

// The corner of the address bar's suggestion panel, which the focused address
// bar shares at its top.
inline constexpr int kOmniboxPanelCornerRadius = 8;

// The floating address bar's box, the new tab page's search box, and the
// suggestion panel it opens into.
inline constexpr int kFloatingUrlBarCornerRadius = 12;

// Little Rime's one row of chrome, the window's title row, which holds its
// toolbar beside the window buttons.
inline constexpr int kLittleRimeRowHeight = 40;

// The horizontal tab row's buttons. At rest the New Tab button is a dim plus
// with no background; on hover a faint square shows behind it and the plus
// brightens.
inline constexpr int kTabRowButtonSize = 32;
inline constexpr int kTabRowButtonCornerRadius = 10;
inline constexpr float kTabRowButtonHoverOpacity = 0.08f;
inline constexpr float kNewTabIconOpacity = 0.4f;
inline constexpr float kNewTabIconHoveredOpacity = 0.73f;

// A tab's close button, which shows while the pointer is over the tab. Its
// square reaches past the tab's contents, which leaves 4 DIPs between it and
// the tab's edge, as in Aside.
inline constexpr int kTabCloseButtonSize = 24;
inline constexpr int kTabCloseButtonCornerRadius = 5;
inline constexpr int kTabCloseButtonEndOutset = 5;
inline constexpr float kTabCloseButtonHoverOpacity = 0.08f;

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_ASIDE_METRICS_H_
