// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_SIDEBAR_HEADER_VIEW_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_SIDEBAR_HEADER_VIEW_H_

#include <memory>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/view.h"

class BrowserAppMenuButton;
class BrowserView;
class TopContainerButton;
class ToolbarView;

namespace gfx {
struct VectorIcon;
}  // namespace gfx

namespace tabs {
class VerticalTabStripStateController;
}  // namespace tabs

namespace views {
class Button;
}  // namespace views

namespace rime {

// The app menu button with the sidebar's thin-line icon, for the sidebar
// header and for the end of the horizontal tab row. It stands in for the
// toolbar's app menu button, which hides in those layouts.
std::unique_ptr<BrowserAppMenuButton> CreateAsideAppMenuButton(
    ToolbarView* toolbar);

// The button at the start of the horizontal tab row, as in Aside: it moves
// the tabs into the sidebar.
std::unique_ptr<views::Button> CreateShowSidebarButton(
    BrowserView* browser_view);

// The row at the top of the vertical tab strip: the app menu on the left, then
// tab search and the collapse toggle on the right. The space between them
// drags the window. A collapsed strip shows only the collapse toggle.
class SidebarHeaderView : public views::View {
  METADATA_HEADER(SidebarHeaderView, views::View)

 public:
  static constexpr int kHeight = 40;

  SidebarHeaderView(BrowserView* browser_view,
                    tabs::VerticalTabStripStateController* state_controller);
  SidebarHeaderView(const SidebarHeaderView&) = delete;
  SidebarHeaderView& operator=(const SidebarHeaderView&) = delete;
  ~SidebarHeaderView() override;

  // Null if the toolbar has no view-based app menu (the WebUI app menu).
  BrowserAppMenuButton* app_menu_button() { return app_menu_button_; }
  views::Button* tab_search_button();

  // Called by the region view when the strip starts to collapse or finishes
  // expanding.
  void SetCollapsed(bool collapsed);

  // `point` is in this view's coordinates. Only the visible buttons are not
  // part of the caption.
  bool IsPositionInWindowCaption(const gfx::Point& point);

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void Layout(PassKey) override;
  void AddedToWidget() override;
  void RemovedFromWidget() override;
  void OnThemeChanged() override;

 private:
  void OnCollapseButtonPressed();
  void OnTabSearchButtonPressed();

  // Whether there is room for every button rather than only the toggle.
  bool ShouldShowAllButtons() const;

  // Redraws the icons, which follow the window's active state, and refreshes
  // the toggle's icon and text for the current collapse state.
  void UpdateButtons();

  const gfx::VectorIcon& GetCollapseIcon() const;

  const raw_ptr<BrowserView> browser_view_;
  const raw_ptr<tabs::VerticalTabStripStateController> state_controller_;

  bool collapsed_ = false;

  raw_ptr<BrowserAppMenuButton> app_menu_button_ = nullptr;
  raw_ptr<TopContainerButton> tab_search_button_ = nullptr;
  raw_ptr<TopContainerButton> collapse_button_ = nullptr;

  base::CallbackListSubscription paint_as_active_subscription_;
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_SIDEBAR_HEADER_VIEW_H_
