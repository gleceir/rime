// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_PAGE_COLOR_CONTROLLER_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_PAGE_COLOR_CONTROLLER_H_

#include <optional>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "content/public/browser/web_contents_observer.h"
#include "third_party/skia/include/core/SkColor.h"

class BrowserView;

namespace views {
class View;
}  // namespace views

namespace rime {

// Gives the toolbar the color of the active page while the toolbar and page
// form one panel: the page's theme color if it has one, otherwise its
// background color. See page_color.h for how the color reaches the toolbar.
//
// On the new tab page the panel shows the window material instead, darkened,
// and the page is drawn straight onto it. The floating URL bar for a new tab
// looks the same: while it's open, the page is hidden behind the material.
class PageColorController : public TabStripModelObserver,
                            public content::WebContentsObserver {
 public:
  // `panel_border` is shown exactly when the toolbar and page form a panel.
  PageColorController(BrowserView* browser_view, views::View* panel_border);
  PageColorController(const PageColorController&) = delete;
  PageColorController& operator=(const PageColorController&) = delete;
  ~PageColorController() override;

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;
  void OnSplitTabChanged(const SplitTabChange& change) override;

  // content::WebContentsObserver:
  void PrimaryPageChanged(content::Page& page) override;
  void DidStartNavigation(
      content::NavigationHandle* navigation_handle) override;
  void DidChangeThemeColor() override;
  void OnBackgroundColorChanged() override;

 private:
  // Updates once the current task is done, so that several changes in a row
  // theme the window once, and never in the middle of a layout.
  void ScheduleUpdate();
  void Update();

  // Whether the page panel can show the window material: it has to be there,
  // with the material behind it, in the normal contrast mode.
  bool CanColorPanel();
  bool ShouldShowGlassPage();
  std::optional<SkColor> GetDesiredColor();
  bool IsFloatingUrlBarOpeningNewTab();
  // Hides `contents`, and shows the page hidden before.
  void SetHiddenContents(content::WebContents* contents);

  const raw_ptr<BrowserView> browser_view_;
  const raw_ptr<views::View> panel_border_;
  base::CallbackListSubscription panel_border_visible_subscription_;
  base::CallbackListSubscription floating_url_bar_subscription_;
  // The page hidden behind the floating URL bar for a new tab.
  base::WeakPtr<content::WebContents> hidden_contents_;
  bool update_scheduled_ = false;

  base::WeakPtrFactory<PageColorController> weak_factory_{this};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_PAGE_COLOR_CONTROLLER_H_
