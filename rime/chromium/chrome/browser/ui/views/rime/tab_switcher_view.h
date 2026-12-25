// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_TAB_SWITCHER_VIEW_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_TAB_SWITCHER_VIEW_H_

#include <cstddef>
#include <memory>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/timer/timer.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "chrome/browser/ui/thumbnails/thumbnail_image.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/events/event_handler.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_observer.h"

class BrowserView;
class TabStripModel;

namespace aura {
class Window;
}  // namespace aura

namespace rime {

class TabSwitcherView;

// One card in the switcher: a tab, or the two tabs of a split shown side by
// side, left to right.
struct TabSwitcherEntry {
  TabSwitcherEntry();
  TabSwitcherEntry(const TabSwitcherEntry&) = delete;
  TabSwitcherEntry& operator=(const TabSwitcherEntry&) = delete;
  ~TabSwitcherEntry();

  std::vector<tabs::TabHandle> tabs;
  // The tab that choosing the card activates: for a split, the half that was
  // used last.
  tabs::TabHandle target;
  // Page snapshots, one per tab, empty until the capturer has one.
  std::vector<gfx::ImageSkia> thumbnails;
  std::vector<std::unique_ptr<ThumbnailImage::Subscription>> subscriptions;
};

// A visual Ctrl+Tab, as in Dia and Arc. While Ctrl is held after Ctrl+Tab, a
// panel of recent tabs shows over the page, each with a snapshot of its page.
// Tab and Shift+Tab (and the arrow keys) move the highlight, releasing Ctrl
// switches to the highlighted tab, and Escape cancels. A quick tap switches
// right away without showing the panel. The order is the one Ctrl+Tab cycles
// in: most recently used first when helium.browser.mru_tab_cycling is on, tab
// strip order otherwise. Off with rime.tab_switcher_enabled.
class TabSwitcherController : public ui::EventHandler,
                              public TabStripModelObserver,
                              public views::WidgetObserver {
 public:
  explicit TabSwitcherController(BrowserView* browser_view);
  TabSwitcherController(const TabSwitcherController&) = delete;
  TabSwitcherController& operator=(const TabSwitcherController&) = delete;
  ~TabSwitcherController() override;

  // Handles Ctrl+Tab, or Ctrl+Shift+Tab when `forward` is false. Returns false
  // when the switcher is off or has nothing to switch between, and the
  // command should run as it always does.
  bool HandleCycleCommand(bool forward);

  bool IsActive() const { return active_; }

  // Called by the panel.
  const std::vector<std::unique_ptr<TabSwitcherEntry>>& entries() const {
    return entries_;
  }
  size_t selected() const { return selected_; }
  void OnCardPressed(size_t index);

  // ui::EventHandler:
  void OnKeyEvent(ui::KeyEvent* event) override;
  void OnMouseEvent(ui::MouseEvent* event) override;

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;
  void OnTabChangedAt(tabs::TabInterface* tab,
                      TabChangeType change_type) override;

  // views::WidgetObserver:
  void OnWidgetActivationChanged(views::Widget* widget, bool active) override;
  void OnWidgetDestroying(views::Widget* widget) override;

 private:
  bool IsEnabled() const;
  // Fills `entries_` in cycling order, the current tab first.
  void BuildEntries();
  void SubscribeToThumbnails(TabSwitcherEntry* entry);
  void OnThumbnail(TabSwitcherEntry* entry,
                   size_t half,
                   gfx::ImageSkia image);

  void Move(int delta);
  void MoveRows(int delta);
  void ShowPanel();
  void UpdatePanelBounds();
  // Polls Ctrl in case its release went to another window.
  void CheckCtrl();

  // Switches to the highlighted card's tab and closes.
  void Commit();
  // Closes without switching.
  void Close();

  const raw_ptr<BrowserView> browser_view_;

  bool active_ = false;
  std::vector<std::unique_ptr<TabSwitcherEntry>> entries_;
  size_t selected_ = 0;

  base::OneShotTimer show_timer_;
  base::RepeatingTimer ctrl_poll_timer_;
  raw_ptr<aura::Window> event_window_ = nullptr;
  raw_ptr<TabSwitcherView> panel_ = nullptr;

  base::ScopedObservation<views::Widget, views::WidgetObserver>
      widget_observation_{this};

  base::WeakPtrFactory<TabSwitcherController> weak_ptr_factory_{this};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_TAB_SWITCHER_VIEW_H_
