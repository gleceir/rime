// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_PAGE_PANEL_BORDER_VIEW_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_PAGE_PANEL_BORDER_VIEW_H_

#include <optional>

#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/view.h"

class BrowserView;

namespace rime {

// Whether the toolbar and the page form one rounded panel that floats in the
// window, as in Aside: beside a docked vertical tab strip, or below the row of
// horizontal tabs. It only looks at state, never at the layout, so the frame
// can ask before the browser view lays out.
bool ShouldShowPagePanelCard(const BrowserView& browser_view);

// Whether the panel runs to the top of the window, beside a docked vertical
// tab strip, so the caption buttons go inside it at the end of the toolbar.
// With horizontal tabs they stay at the end of the tab row instead.
bool ShouldPlaceCaptionButtonsInPagePanel(const BrowserView& browser_view);

// Sits behind the page panel and is one border thickness bigger on every side.
// It paints the panel's soft shadow and, on a light window, the faint edge
// that hugs its rounded corners, both as for a split page's card, and the
// divider that shows through the gap the layout leaves between the toolbar and
// the page. It ignores events, so the margins around the panel stay window frame.
class PagePanelBorderView : public views::View {
  METADATA_HEADER(PagePanelBorderView, views::View)

 public:
  PagePanelBorderView();
  PagePanelBorderView(const PagePanelBorderView&) = delete;
  PagePanelBorderView& operator=(const PagePanelBorderView&) = delete;
  ~PagePanelBorderView() override;

  // The panel itself, in the parent's coordinates.
  gfx::Rect GetPanelBounds() const;

  // Sets the divider below the toolbar, in this view's coordinates. Empty for
  // none.
  void SetDividerBounds(const gfx::Rect& divider_bounds);

  // In split view the card ends with the toolbar, at `bottom` in this view's
  // coordinates, and each split page is a card of its own below it, with the
  // window material showing around them. At or above the panel's top, as when
  // the toolbar heads one of the split pages, the panel paints nothing. Empty
  // when not split.
  void SetSplitCardBottom(std::optional<int> bottom);

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override;

 private:
  gfx::Rect divider_bounds_;
  std::optional<int> split_card_bottom_;
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_PAGE_PANEL_BORDER_VIEW_H_
