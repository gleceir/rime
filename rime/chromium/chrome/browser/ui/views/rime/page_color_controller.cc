// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/page_color_controller.h"

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/rime/page_color.h"
#include "chrome/browser/ui/views/rime/page_panel_border_view.h"
#include "content/public/browser/web_contents.h"
#include "ui/gfx/color_utils.h"
#include "ui/native_theme/native_theme.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace rime {

PageColorController::PageColorController(BrowserView* browser_view,
                                         views::View* panel_border)
    : browser_view_(browser_view), panel_border_(panel_border) {
  EnsurePageColorMixerRegistered();
  TabStripModel* const tab_strip_model =
      browser_view_->browser()->GetTabStripModel();
  tab_strip_model->AddObserver(this);
  Observe(tab_strip_model->GetActiveWebContents());
  if (panel_border_) {
    panel_border_visible_subscription_ =
        panel_border_->AddVisibleChangedCallback(base::BindRepeating(
            &PageColorController::ScheduleUpdate, base::Unretained(this)));
  }
  ScheduleUpdate();
}

PageColorController::~PageColorController() {
  browser_view_->browser()->GetTabStripModel()->RemoveObserver(this);
}

void PageColorController::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (selection.active_tab_changed() ||
      change.type() == TabStripModelChange::kReplaced) {
    Observe(tab_strip_model->GetActiveWebContents());
    ScheduleUpdate();
  }
}

void PageColorController::PrimaryPageChanged(content::Page& page) {
  ScheduleUpdate();
}

void PageColorController::DidChangeThemeColor() {
  ScheduleUpdate();
}

void PageColorController::OnBackgroundColorChanged() {
  ScheduleUpdate();
}

void PageColorController::ScheduleUpdate() {
  if (update_scheduled_) {
    return;
  }
  update_scheduled_ = true;
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&PageColorController::Update,
                                weak_factory_.GetWeakPtr()));
}

void PageColorController::Update() {
  update_scheduled_ = false;
  views::Widget* const widget = browser_view_->GetWidget();
  if (!widget) {
    return;
  }
  if (SetPageColor(widget, GetDesiredColor())) {
    widget->ScheduleThemeChanged();
  }
}

std::optional<SkColor> PageColorController::GetDesiredColor() {
  if (!ShouldShowPagePanelCard(*browser_view_) ||
      browser_view_->GetProfile()->IsOffTheRecord()) {
    return std::nullopt;
  }
  const ui::NativeTheme* const native_theme = browser_view_->GetNativeTheme();
  if (native_theme &&
      (native_theme->preferred_contrast() ==
           ui::NativeTheme::PreferredContrast::kMore ||
       native_theme->forced_colors() !=
           ui::ColorProviderKey::ForcedColors::kNone)) {
    return std::nullopt;
  }
  content::WebContents* const contents = web_contents();
  if (!contents) {
    return std::nullopt;
  }
  // A translucent color would show the window material through the toolbar
  // but not through the page.
  auto opaque = [](std::optional<SkColor> color) {
    return color && SkColorGetA(*color) == SK_AlphaOPAQUE ? color
                                                          : std::nullopt;
  };
  const std::optional<SkColor> theme_color = opaque(contents->GetThemeColor());
  const std::optional<SkColor> background =
      opaque(contents->GetBackgroundColor());
  // Some sites set a dark theme color over a light page, for phone browsers.
  // The toolbar is meant to read as part of the page, so then the page's own
  // background wins.
  if (theme_color && background &&
      color_utils::IsDark(*theme_color) != color_utils::IsDark(*background)) {
    return background;
  }
  return theme_color ? theme_color : background;
}

}  // namespace rime
