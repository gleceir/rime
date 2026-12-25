// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_PANE_GRIP_VIEW_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_PANE_GRIP_VIEW_H_

#include <memory>

#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/view.h"

namespace rime {

class SplitPaneMenu;

// The grip at the start of the toolbar while the toolbar heads a split page's
// card, as the other page's header has one: it drags the page that has focus.
// See SplitPaneDrag. It shows only then. A right-click on it shows the split
// menu for that page, as on the other page's header.
class SplitPaneGripView : public views::View,
                          public views::ContextMenuController {
  METADATA_HEADER(SplitPaneGripView, views::View)

 public:
  SplitPaneGripView();
  SplitPaneGripView(const SplitPaneGripView&) = delete;
  SplitPaneGripView& operator=(const SplitPaneGripView&) = delete;
  ~SplitPaneGripView() override;

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void OnPaint(gfx::Canvas* canvas) override;
  bool OnMousePressed(const ui::MouseEvent& event) override;
  bool OnMouseDragged(const ui::MouseEvent& event) override;
  void OnMouseReleased(const ui::MouseEvent& event) override;
  void OnMouseCaptureLost() override;
  void OnMouseEntered(const ui::MouseEvent& event) override;
  void OnMouseExited(const ui::MouseEvent& event) override;
  ui::Cursor GetCursor(const ui::MouseEvent& event) override;
  void AddedToWidget() override;
  void RemovedFromWidget() override;

  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(
      views::View* source,
      const gfx::Point& point,
      ui::mojom::MenuSourceType source_type) override;

 private:
  std::unique_ptr<SplitPaneMenu> menu_;
  bool hovered_ = false;
  bool pressed_ = false;
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_PANE_GRIP_VIEW_H_
