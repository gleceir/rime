// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/sidebar_header_view.h"

#include <algorithm>
#include <memory>
#include <string>

#include "base/functional/bind.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/browser/ui/ui_features.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/tabs/vertical/top_container_button.h"
#include "chrome/browser/ui/views/toolbar/browser_app_menu_button.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "chrome/grit/branded_strings.h"
#include "chrome/grit/generated_resources.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/vector_icons.h"
#include "ui/views/widget/widget.h"

namespace rime {

namespace {

// Space between the two buttons on the right.
constexpr int kTrailingButtonGap = 2;

bool IsHitInChild(views::View* parent,
                  views::View* child,
                  const gfx::Point& point) {
  if (!child || !child->GetVisible()) {
    return false;
  }
  gfx::Point point_in_child = point;
  views::View::ConvertPointToTarget(parent, child, &point_in_child);
  return child->HitTestPoint(point_in_child);
}

}  // namespace

SidebarHeaderView::SidebarHeaderView(
    BrowserView* browser_view,
    tabs::VerticalTabStripStateController* state_controller)
    : browser_view_(browser_view), state_controller_(state_controller) {
  collapsed_ = state_controller_ && state_controller_->IsCollapsed();

  // Children are added left to right so focus order follows what is shown.
  // With the WebUI app menu the toolbar has no views menu button to stand in
  // for, so the header shows only its right side.
  if (ToolbarView* toolbar = browser_view_->toolbar();
      toolbar && !features::IsWebUIAppMenuButtonEnabled()) {
    auto app_menu_button = std::make_unique<BrowserAppMenuButton>(toolbar);
    app_menu_button->SetFlipCanvasOnPaintForRTLUI(true);
    app_menu_button->GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_ACCNAME_APP));
    app_menu_button->SetTooltipText(
        l10n_util::GetStringUTF16(IDS_APPMENU_TOOLTIP));
    app_menu_button_ = AddChildView(std::move(app_menu_button));
  }

  tab_search_button_ = AddChildView(std::make_unique<TopContainerButton>());
  tab_search_button_->SetCallback(
      base::BindRepeating(&SidebarHeaderView::OnTabSearchButtonPressed,
                          base::Unretained(this)));
  const std::u16string search_text =
      l10n_util::GetStringUTF16(IDS_TOOLTIP_TAB_SEARCH);
  tab_search_button_->SetTooltipText(search_text);
  tab_search_button_->GetViewAccessibility().SetName(search_text);

  collapse_button_ = AddChildView(std::make_unique<TopContainerButton>());
  collapse_button_->SetCallback(
      base::BindRepeating(&SidebarHeaderView::OnCollapseButtonPressed,
                          base::Unretained(this)));

  UpdateButtons();
}

SidebarHeaderView::~SidebarHeaderView() = default;

views::Button* SidebarHeaderView::tab_search_button() {
  return tab_search_button_;
}

void SidebarHeaderView::SetCollapsed(bool collapsed) {
  if (collapsed_ == collapsed) {
    return;
  }
  collapsed_ = collapsed;
  UpdateButtons();
  InvalidateLayout();
}

bool SidebarHeaderView::IsPositionInWindowCaption(const gfx::Point& point) {
  for (views::View* child : children()) {
    if (IsHitInChild(this, child, point)) {
      return false;
    }
  }
  return true;
}

gfx::Size SidebarHeaderView::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  // The width follows the strip; only the toggle has to fit.
  const int padding =
      GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding);
  return gfx::Size(collapse_button_->GetPreferredSize().width() + 2 * padding,
                   kHeight);
}

void SidebarHeaderView::Layout(PassKey) {
  const gfx::Rect bounds = GetContentsBounds();
  const int padding =
      GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding);

  auto place = [&](views::View* view, int x) {
    const gfx::Size size = view->GetPreferredSize();
    const int y = bounds.y() + std::max(0, (bounds.height() - size.height()) / 2);
    view->SetBoundsRect(gfx::Rect(x, y, size.width(), size.height()));
  };

  const bool show_all = ShouldShowAllButtons();
  if (app_menu_button_) {
    app_menu_button_->SetVisible(show_all);
  }
  tab_search_button_->SetVisible(show_all);

  const int toggle_width = collapse_button_->GetPreferredSize().width();
  if (!show_all) {
    place(collapse_button_,
          bounds.x() + std::max(0, (bounds.width() - toggle_width) / 2));
    return;
  }

  int trailing_x = bounds.right() - padding - toggle_width;
  place(collapse_button_, trailing_x);
  trailing_x -=
      kTrailingButtonGap + tab_search_button_->GetPreferredSize().width();
  place(tab_search_button_, trailing_x);

  if (app_menu_button_) {
    place(app_menu_button_, bounds.x() + padding);
  }
}

void SidebarHeaderView::AddedToWidget() {
  paint_as_active_subscription_ =
      GetWidget()->RegisterPaintAsActiveChangedCallback(base::BindRepeating(
          &SidebarHeaderView::UpdateButtons, base::Unretained(this)));
  UpdateButtons();
}

void SidebarHeaderView::RemovedFromWidget() {
  paint_as_active_subscription_ = {};
}

void SidebarHeaderView::OnThemeChanged() {
  views::View::OnThemeChanged();
  UpdateButtons();
}

void SidebarHeaderView::OnCollapseButtonPressed() {
  if (state_controller_) {
    state_controller_->RequestCollapse(!state_controller_->IsCollapsed());
  }
}

void SidebarHeaderView::OnTabSearchButtonPressed() {
  // Once BrowserView anchors the tab search bubble here, the bubble host
  // takes over presses; this covers the time before that.
  chrome::ExecuteCommand(browser_view_->browser(), IDC_TAB_SEARCH);
}

bool SidebarHeaderView::ShouldShowAllButtons() const {
  // A collapsed strip that is expanded on hover is wide again, so the width
  // decides as well as the state.
  return !collapsed_ || width() >= tabs::kVerticalTabStripCollapseSnapWidth;
}

void SidebarHeaderView::UpdateButtons() {
  // TopContainerButton only takes vector icons and colors them for the
  // window's active state.
  tab_search_button_->UpdateIcon(
      ui::ImageModel::FromVectorIcon(vector_icons::kSearchIcon));
  collapse_button_->UpdateIcon(
      ui::ImageModel::FromVectorIcon(GetCollapseIcon()));

  const std::u16string text = l10n_util::GetStringUTF16(
      collapsed_ ? IDS_EXPAND_VERTICAL_TABS : IDS_COLLAPSE_VERTICAL_TABS);
  collapse_button_->SetTooltipText(text);
  collapse_button_->GetViewAccessibility().SetName(text);
}

const gfx::VectorIcon& SidebarHeaderView::GetCollapseIcon() const {
  return state_controller_ && state_controller_->IsTabStripRightAligned()
             ? views::kSidebarRightIcon
             : views::kSidebarLeftIcon;
}

BEGIN_METADATA(SidebarHeaderView)
END_METADATA

}  // namespace rime
