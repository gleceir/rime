// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/split_pane_menu.h"

#include "chrome/browser/ui/tabs/split_tab_menu_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace rime {

SplitPaneMenu::SplitPaneMenu() = default;

SplitPaneMenu::~SplitPaneMenu() {
  // The runner uses the model, so it goes first.
  runner_.reset();
}

void SplitPaneMenu::Show(views::View* source,
                         TabStripModel* tab_strip_model,
                         content::WebContents* contents,
                         const gfx::Point& point,
                         ui::mojom::MenuSourceType source_type) {
  if (!source || !source->GetWidget() || !tab_strip_model || !contents) {
    return;
  }
  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(contents);
  if (!tab || !tab->IsSplit() ||
      tab_strip_model->GetIndexOfTab(tab) == TabStripModel::kNoTab) {
    return;
  }
  if (runner_ && runner_->IsRunning()) {
    runner_->Cancel();
  }
  runner_.reset();
  model_ = std::make_unique<SplitTabMenuModel>(
      tab_strip_model, SplitTabMenuModel::MenuSource::kMiniToolbar,
      tab->GetHandle());
  runner_ = std::make_unique<views::MenuRunner>(
      model_.get(),
      views::MenuRunner::HAS_MNEMONICS | views::MenuRunner::CONTEXT_MENU);
  runner_->RunMenuAt(source->GetWidget(), nullptr,
                     gfx::Rect(point, gfx::Size()),
                     views::MenuAnchorPosition::kTopLeft, source_type);
}

}  // namespace rime
