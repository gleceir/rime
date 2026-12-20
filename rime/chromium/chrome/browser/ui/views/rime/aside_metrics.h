// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_ASIDE_METRICS_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_ASIDE_METRICS_H_

namespace rime {

// Sizes of the Aside-style window: a full-height sidebar beside one panel that
// holds the toolbar and the page.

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

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_ASIDE_METRICS_H_
