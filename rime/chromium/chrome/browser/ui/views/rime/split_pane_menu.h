// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_PANE_MENU_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_PANE_MENU_H_

#include <memory>

#include "ui/base/mojom/menu_source_type.mojom-forward.h"

class SplitTabMenuModel;
class TabStripModel;

namespace content {
class WebContents;
}

namespace gfx {
class Point;
}

namespace views {
class MenuRunner;
class View;
}  // namespace views

namespace rime {

// The right-click menu of a split page's header and of the toolbar's grip:
// Chromium's split menu for one page, as its mini toolbar shows it. Its
// "Separate views" pulls the page out of the split into a tab of its own, and
// it can also swap the pages or close this one.
class SplitPaneMenu {
 public:
  SplitPaneMenu();
  SplitPaneMenu(const SplitPaneMenu&) = delete;
  SplitPaneMenu& operator=(const SplitPaneMenu&) = delete;
  ~SplitPaneMenu();

  // Shows the menu for `contents`, a page of a split in `tab_strip_model`, at
  // `point` in screen coordinates. Does nothing if `contents` isn't in a split.
  void Show(views::View* source,
            TabStripModel* tab_strip_model,
            content::WebContents* contents,
            const gfx::Point& point,
            ui::mojom::MenuSourceType source_type);

 private:
  std::unique_ptr<SplitTabMenuModel> model_;
  std::unique_ptr<views::MenuRunner> runner_;
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_PANE_MENU_H_
