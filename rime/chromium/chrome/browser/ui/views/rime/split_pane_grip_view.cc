// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/split_pane_grip_view.h"

#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/views/rime/split_pane_drag.h"
#include "chrome/browser/ui/views/rime/split_pane_menu.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/cursor/cursor.h"
#include "ui/base/cursor/mojom/cursor_type.mojom-shared.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/widget/widget.h"

namespace rime {

namespace {

// As wide as the grip's hover chip with a little room either side, so the
// grip sits apart from Back.
constexpr gfx::Size kGripSize(22, 28);

}  // namespace

SplitPaneGripView::SplitPaneGripView() {
  // The page's header row and the tab's menu do what the grip does, for
  // keyboard and screen reader users.
  GetViewAccessibility().SetIsIgnored(true);
  set_context_menu_controller(this);
  SetVisible(false);
}

SplitPaneGripView::~SplitPaneGripView() = default;

void SplitPaneGripView::ShowContextMenuForViewImpl(
    views::View* source,
    const gfx::Point& point,
    ui::mojom::MenuSourceType source_type) {
  SplitPaneDrag* const drag = SplitPaneDrag::ForView(this);
  if (!drag || drag->IsDragging() || !drag->GetActiveContents()) {
    return;
  }
  if (!menu_) {
    menu_ = std::make_unique<SplitPaneMenu>();
  }
  menu_->Show(this, drag->tab_strip_model(), drag->GetActiveContents(), point,
              source_type);
}

gfx::Size SplitPaneGripView::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return kGripSize;
}

void SplitPaneGripView::OnPaint(gfx::Canvas* canvas) {
  const ui::ColorProvider* const provider = GetColorProvider();
  if (!provider) {
    return;
  }
  PaintSplitGrip(canvas, gfx::RectF(GetLocalBounds()).CenterPoint(),
                 provider->GetColor(kColorToolbarButtonIcon),
                 hovered_ || pressed_);
}

bool SplitPaneGripView::OnMousePressed(const ui::MouseEvent& event) {
  if (!event.IsOnlyLeftMouseButton()) {
    return false;
  }
  SplitPaneDrag* const drag = SplitPaneDrag::ForView(this);
  if (!drag || !drag->GetActiveContents()) {
    return false;
  }
  pressed_ = true;
  gfx::Point point = event.location();
  ConvertPointToScreen(this, &point);
  drag->Press(drag->GetActiveContents(), point);
  SchedulePaint();
  return true;
}

bool SplitPaneGripView::OnMouseDragged(const ui::MouseEvent& event) {
  if (pressed_) {
    if (SplitPaneDrag* const drag = SplitPaneDrag::ForView(this)) {
      gfx::Point point = event.location();
      ConvertPointToScreen(this, &point);
      drag->Drag(point);
    }
  }
  return true;
}

void SplitPaneGripView::OnMouseReleased(const ui::MouseEvent& event) {
  if (!pressed_) {
    return;
  }
  pressed_ = false;
  SchedulePaint();
  SplitPaneDrag* const drag = SplitPaneDrag::ForView(this);
  if (!drag) {
    return;
  }
  gfx::Point point = event.location();
  ConvertPointToScreen(this, &point);
  if (!drag->Release(point)) {
    // A click: the page already has focus, so give it the keyboard.
    if (content::WebContents* const contents = drag->GetActiveContents()) {
      contents->Focus();
    }
  }
}

void SplitPaneGripView::OnMouseCaptureLost() {
  if (!pressed_) {
    return;
  }
  pressed_ = false;
  SchedulePaint();
  if (SplitPaneDrag* const drag = SplitPaneDrag::ForView(this)) {
    drag->Cancel();
  }
}

void SplitPaneGripView::OnMouseEntered(const ui::MouseEvent& event) {
  hovered_ = true;
  SchedulePaint();
}

void SplitPaneGripView::OnMouseExited(const ui::MouseEvent& event) {
  hovered_ = false;
  SchedulePaint();
}

ui::Cursor SplitPaneGripView::GetCursor(const ui::MouseEvent& event) {
  return ui::mojom::CursorType::kMove;
}

void SplitPaneGripView::AddedToWidget() {
  SplitPaneDrag::SetToolbarGrip(GetWidget(), this);
}

void SplitPaneGripView::RemovedFromWidget() {
  SplitPaneDrag::SetToolbarGrip(GetWidget(), nullptr);
}

BEGIN_METADATA(SplitPaneGripView)
END_METADATA

}  // namespace rime
