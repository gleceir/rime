// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_TAB_GROUP_PREVIEW_BUBBLE_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_TAB_GROUP_PREVIEW_BUBBLE_H_

#include <memory>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/timer/timer.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/tabs/common/tab_group_header_view.h"
#include "chrome/browser/ui/views/tabs/hovercard/tab_hover_card_controller.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/events/event_observer.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/view.h"
#include "ui/views/view_observer.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_observer.h"

class TabGroup;

namespace views {
class BubbleDialogDelegate;
class EventMonitor;
}  // namespace views

namespace rime {

class TabGroupPreviewBubbleView;

// As in Dia, resting the pointer on a collapsed group's header opens a list
// of the group's tabs beside it in the sidebar, or below it in the horizontal
// tab row. Clicking a row switches to that tab, and middle-clicking one closes
// it. The list stays open while the pointer is over the header or the list.
class TabGroupPreviewController : public ui::EventObserver,
                                  public views::ViewObserver,
                                  public views::WidgetObserver {
 public:
  // What the controller needs from the header's tab strip.
  class Source {
   public:
    virtual ~Source() = default;
    // The header's group, or null once it is gone.
    virtual const TabGroup* GetTabGroup() const = 0;
    // The header's own conditions for showing the list, such as its editor
    // bubble being closed.
    virtual bool CanShowPreview() const = 0;
    virtual std::unique_ptr<ExpandOnHoverLock> AcquireExpandOnHoverLock();
    virtual std::unique_ptr<TabHoverCardController::ScopedHideHoverCardLock>
    AcquireHoverCardHideLock();
  };

  // For a header in the sidebar. `can_show` adds the header's own
  // conditions.
  TabGroupPreviewController(views::View* header,
                            TabGroupHeaderView::Delegate& delegate,
                            base::RepeatingCallback<bool()> can_show);
  // For any header; the list opens at `arrow` of the header.
  TabGroupPreviewController(views::View* header,
                            std::unique_ptr<Source> source,
                            views::BubbleBorder::Arrow arrow);
  TabGroupPreviewController(const TabGroupPreviewController&) = delete;
  TabGroupPreviewController& operator=(const TabGroupPreviewController&) =
      delete;
  ~TabGroupPreviewController() override;

  void OnHeaderHoverChanged(bool hovered);
  // The group's tabs, title or collapsed state changed.
  void OnGroupChanged();
  void Hide();
  bool IsShowing() const { return !!widget_; }

  // Called by the bubble.
  void OnBubbleHoverChanged(bool hovered);
  void OnRowPressed(tabs::TabHandle tab, const ui::Event& event);

  // ui::EventObserver:
  void OnEvent(const ui::Event& event) override;

  // views::ViewObserver:
  void OnViewRemovedFromWidget(views::View* observed_view) override;
  void OnViewIsDeleting(views::View* observed_view) override;

  // views::WidgetObserver:
  void OnWidgetClosing(views::Widget* widget) override;
  void OnWidgetDestroying(views::Widget* widget) override;

 private:
  bool CanShow() const;
  std::vector<tabs::TabInterface*> GetTabs() const;
  void Show();
  void ScheduleHide();
  void RefreshRows();
  void OnBubbleClosed(views::Widget::ClosedReason reason);

  const raw_ptr<views::View> header_;
  const std::unique_ptr<Source> source_;
  const views::BubbleBorder::Arrow arrow_;

  bool header_hovered_ = false;
  bool bubble_hovered_ = false;
  base::OneShotTimer show_timer_;
  base::OneShotTimer hide_timer_;

  std::unique_ptr<views::BubbleDialogDelegate> bubble_delegate_;
  std::unique_ptr<views::Widget> widget_;
  raw_ptr<TabGroupPreviewBubbleView> bubble_ = nullptr;
  std::unique_ptr<views::EventMonitor> event_monitor_;
  std::unique_ptr<ExpandOnHoverLock> expand_on_hover_lock_;
  // The hover card lock points at the tab strip's hover card controller,
  // which is deleted before the strip's headers, so the list closes, and lets
  // go of the lock, as soon as the header leaves its window or the window
  // closes.
  std::unique_ptr<TabHoverCardController::ScopedHideHoverCardLock>
      hover_card_hide_lock_;
  base::ScopedObservation<views::View, views::ViewObserver>
      header_observation_{this};
  base::ScopedObservation<views::Widget, views::WidgetObserver>
      anchor_widget_observation_{this};

  base::WeakPtrFactory<TabGroupPreviewController> weak_ptr_factory_{this};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_TAB_GROUP_PREVIEW_BUBBLE_H_
