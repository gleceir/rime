// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/page_color_controller.h"

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/rime/settings_window.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/contents_web_view.h"
#include "chrome/browser/ui/views/frame/multi_contents_view.h"
#include "chrome/browser/ui/views/helium/native_frame_materials.h"
#include "chrome/browser/ui/views/rime/page_color.h"
#include "chrome/browser/ui/views/rime/page_panel_border_view.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/color_utils.h"
#include "ui/compositor/layer.h"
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
  pref_change_registrar_.Init(browser_view_->GetProfile()->GetPrefs());
  pref_change_registrar_.Add(
      prefs::kHeliumNativeFrameMaterials,
      base::BindRepeating(&PageColorController::ScheduleUpdate,
                          base::Unretained(this)));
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

void PageColorController::OnSplitTabChanged(const SplitTabChange& change) {
  ScheduleUpdate();
}

void PageColorController::PrimaryPageChanged(content::Page& page) {
  ScheduleUpdate();
}

void PageColorController::DidStartNavigation(
    content::NavigationHandle* navigation_handle) {
  // A new tab shows the new tab page from the start, before it commits.
  if (navigation_handle->IsInPrimaryMainFrame()) {
    ScheduleUpdate();
  }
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

  // The settings window's page draws its sidebar on the window material and
  // its panes in a card of their own, so it is transparent whenever there is
  // material to show.
  if (IsSettingsWindow(browser_view_->browser())) {
    if (MultiContentsView* const multi =
            browser_view_->multi_contents_view()) {
      if (ContentsWebView* const active = multi->GetActiveContentsView()) {
        active->SetBackgroundVisible(
            !helium::ShouldUseNativeFrameMaterials(browser_view_.get()));
      }
    }
    return;
  }

  const bool glass = ShouldShowGlassPage();
  std::optional<SkColor> color;
  if (glass) {
    // The material's darkness follows the frame color, as in
    // BrowserFrameViewWin::OnPaint().
    const ui::ColorProvider* const color_provider = widget->GetColorProvider();
    color = GetGlassPageColor(
        !color_provider ||
        color_utils::IsDark(color_provider->GetColor(ui::kColorFrameActive)));
  } else {
    color = GetDesiredColor();
  }
  const bool color_changed = SetPageColor(widget, color);
  const bool glass_changed = SetGlassPage(widget, glass);
  if (color_changed || glass_changed) {
    widget->ScheduleThemeChanged();
  }
  if (glass_changed) {
    if (panel_border_) {
      panel_border_->SchedulePaint();
    }
    // The toolbar's own background comes and goes with it.
    browser_view_->InvalidateLayout();
  }

  // The new tab page is drawn straight onto the panel. In a split view the
  // other pages stay opaque, but a new tab page still has nothing of its own
  // behind it, so it stands on the window material as it does alone, rather
  // than on white.
  auto is_new_tab_page = [](content::WebContents* page) {
    return page && (IsNewTabPageUrl(page->GetLastCommittedURL()) ||
                    IsNewTabPageUrl(page->GetVisibleURL()));
  };
  const bool split_on_material =
      browser_view_->IsInSplitView() && CanColorPanel() &&
      helium::ShouldUseNativeFrameMaterials(browser_view_.get());
  if (MultiContentsView* const multi = browser_view_->multi_contents_view()) {
    for (ContentsWebView* const view :
         {multi->GetActiveContentsView(), multi->GetInactiveContentsView()}) {
      if (!view) {
        continue;
      }
      const bool on_glass = view == multi->GetActiveContentsView()
                                ? glass || split_on_material
                                : split_on_material;
      view->SetBackgroundVisible(
          !(on_glass && is_new_tab_page(view->web_contents())));
    }
  }
}

bool PageColorController::CanColorPanel() {
  if (!ShouldShowPagePanelCard(*browser_view_) ||
      browser_view_->GetProfile()->IsOffTheRecord()) {
    return false;
  }
  const ui::NativeTheme* const native_theme = browser_view_->GetNativeTheme();
  return !native_theme ||
         (native_theme->preferred_contrast() !=
              ui::NativeTheme::PreferredContrast::kMore &&
          native_theme->forced_colors() ==
              ui::ColorProviderKey::ForcedColors::kNone);
}

bool PageColorController::ShouldShowGlassPage() {
  if (!CanColorPanel() ||
      !helium::ShouldUseNativeFrameMaterials(browser_view_.get()) ||
      browser_view_->IsInSplitView()) {
    return false;
  }
  content::WebContents* const contents = web_contents();
  // While the tab navigates to or from the new tab page, it stays glass until
  // the other page commits, so neither page shows on the wrong background.
  return contents && (IsNewTabPageUrl(contents->GetLastCommittedURL()) ||
                      IsNewTabPageUrl(contents->GetVisibleURL()));
}

std::optional<SkColor> PageColorController::GetDesiredColor() {
  if (!CanColorPanel()) {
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
