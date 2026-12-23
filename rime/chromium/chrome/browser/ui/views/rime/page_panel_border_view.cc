// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/page_panel_border_view.h"

#include <algorithm>

#include "cc/paint/paint_flags.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/helium/helium_layout_state_controller.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/helium/zen_mode_state.h"
#include "chrome/browser/ui/views/rime/aside_metrics.h"
#include "chrome/browser/ui/views/rime/page_color.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"

namespace rime {

bool ShouldPlaceCaptionButtonsInPagePanel(const BrowserView& browser_view) {
  if (!browser_view.ShouldDrawVerticalTabStrip() ||
      browser_view.IsFullscreen()) {
    return false;
  }
  // A floating (zen mode) tab strip lays the toolbar out across the top.
  const ZenModeState zen = browser_view.zen_mode().GetState();
  return !zen.enabled || zen.side_pinned;
}

bool ShouldShowPagePanelCard(const BrowserView& browser_view) {
  if (ShouldPlaceCaptionButtonsInPagePanel(browser_view)) {
    return true;
  }
  // Horizontal tabs in the classic layout: the tab row runs across the top of
  // the window and the panel sits below it. Zen mode slides the top chrome
  // away, so it keeps Helium's own layout.
  if (browser_view.ShouldDrawVerticalTabStrip() ||
      browser_view.IsFullscreen() || !browser_view.GetIsNormalType() ||
      !browser_view.GetTabStripVisible() ||
      browser_view.zen_mode().GetState().enabled) {
    return false;
  }
  const HeliumLayoutStateController* const layout =
      HeliumLayoutStateController::From(
          const_cast<BrowserWindowInterface*>(browser_view.browser()));
  return layout && layout->IsClassicLayout();
}

PagePanelBorderView::PagePanelBorderView() {
  SetCanProcessEventsWithinSubtree(false);
  SetVisible(false);
}

PagePanelBorderView::~PagePanelBorderView() = default;

gfx::Rect PagePanelBorderView::GetPanelBounds() const {
  gfx::Rect panel = bounds();
  panel.Inset(kPagePanelBorderThickness);
  return panel;
}

void PagePanelBorderView::SetDividerBounds(const gfx::Rect& divider_bounds) {
  if (divider_bounds_ == divider_bounds) {
    return;
  }
  divider_bounds_ = divider_bounds;
  SchedulePaint();
}

void PagePanelBorderView::SetSplitCardBottom(std::optional<int> bottom) {
  if (split_card_bottom_ == bottom) {
    return;
  }
  split_card_bottom_ = bottom;
  SchedulePaint();
}

void PagePanelBorderView::OnPaint(gfx::Canvas* canvas) {
  const ui::ColorProvider* const color_provider = GetColorProvider();
  if (!color_provider) {
    return;
  }
  const SkColor border_color =
      color_provider->GetColor(ui::kColorSysStateHoverOnSubtle);
  const SkColor panel_color = color_provider->GetColor(kColorToolbar);

  gfx::RectF inner(GetLocalBounds());
  inner.Inset(kPagePanelBorderThickness);
  if (split_card_bottom_.has_value()) {
    // With nothing of the card left above the split pages, as when the
    // toolbar heads one of the pages, there is no card to paint.
    if (*split_card_bottom_ <= inner.y()) {
      return;
    }
    inner.set_height(*split_card_bottom_ - inner.y());
  }
  gfx::RectF outer = inner;
  outer.Outset(kPagePanelBorderThickness);
  const SkRRect outer_rrect = SkRRect::MakeRectXY(
      gfx::RectFToSkRect(outer),
      kPagePanelCornerRadius + kPagePanelBorderThickness,
      kPagePanelCornerRadius + kPagePanelBorderThickness);
  const SkRRect inner_rrect =
      SkRRect::MakeRectXY(gfx::RectFToSkRect(inner), kPagePanelCornerRadius,
                          kPagePanelCornerRadius);

  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setStyle(cc::PaintFlags::kFill_Style);

  // The panel's own color underneath it, so the divider reads against the
  // toolbar rather than the window material. The new tab page darkens the
  // material instead and has no divider.
  const bool glass = IsGlassPage(GetWidget());
  flags.setColor(glass ? GetGlassPageTint(color_utils::IsDark(panel_color))
                       : panel_color);
  canvas->sk_canvas()->drawRRect(inner_rrect, flags);

  // The outline: the ring between the two rounded rects.
  flags.setColor(border_color);
  canvas->sk_canvas()->drawDRRect(outer_rrect, inner_rrect, flags);

  // In split view the divider can be the card's bottom edge, where the
  // outline already runs.
  if (!glass && !divider_bounds_.IsEmpty() &&
      divider_bounds_.bottom() <= inner.bottom()) {
    // A faint line of the toolbar's own contrast color, so it shows on a
    // toolbar in the page's color too. About half the outline's strength, as
    // in Aside.
    const SkColor divider_color = color_utils::IsDark(panel_color)
                                      ? SkColorSetA(SK_ColorWHITE, 0x14)
                                      : SkColorSetA(SK_ColorBLACK, 0x14);
    flags.setAntiAlias(false);
    canvas->FillRect(divider_bounds_, divider_color);
  }
}

BEGIN_METADATA(PagePanelBorderView)
END_METADATA

}  // namespace rime
