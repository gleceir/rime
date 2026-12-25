// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_HOVER_CARD_INTENT_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_HOVER_CARD_INTENT_H_

#include "base/memory/raw_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/ui/views/tabs/hovercard/hover_card_update_type.h"
#include "ui/gfx/geometry/point.h"
#include "ui/views/view_tracker.h"

class HoverCardAnchorTarget;
class TabHoverCardBubbleView;
class TabHoverCardController;

namespace views {
class View;
}

namespace rime {

// Hover intent for tab hover cards, as in Dia: the card stays open while the
// pointer moves from its tab toward it, so the card's buttons can be reached
// across the gap and over neighboring tabs. An interactive card (one with
// action buttons) also stays open while the pointer rests on it, and closes
// once the pointer has left both the tab and the card.
//
// The controller asks before acting on each hover update. While the pointer
// is inside the "safe triangle" from where it left the tab to the card's near
// edge, for up to kGracePeriod, the update waits; the pointer is then
// sampled until it settles, and the last update that waited is applied.
class HoverCardIntent {
 public:
  static constexpr base::TimeDelta kGracePeriod = base::Milliseconds(300);

  explicit HoverCardIntent(TabHoverCardController* controller);
  HoverCardIntent(const HoverCardIntent&) = delete;
  HoverCardIntent& operator=(const HoverCardIntent&) = delete;
  ~HoverCardIntent();

  // Returns true when the controller should not act on this update now. `card`
  // is the card while it is showing for `current`, or null.
  bool ShouldDefer(HoverCardUpdateType update_type,
                   HoverCardAnchorTarget* current,
                   HoverCardAnchorTarget* next,
                   TabHoverCardBubbleView* card);

  // Drops any waiting update.
  void Reset();

  // Whether `card` takes clicks and the pointer is over it.
  static bool IsPointerOverCard(const TabHoverCardBubbleView* card);

 private:
  void Poll();
  void Apply();
  void SetPending(HoverCardAnchorTarget* target);
  bool IsInSafeTriangle(const gfx::Point& point, const views::View* card) const;

  const raw_ptr<TabHoverCardController> controller_;

  // The card the pointer is heading for.
  views::ViewTracker card_;
  // The update that waits, and its view, which tells whether it still exists.
  raw_ptr<HoverCardAnchorTarget> pending_ = nullptr;
  views::ViewTracker pending_view_;

  bool deferring_ = false;
  // Set while the waiting update is applied, so it isn't deferred again.
  bool applying_ = false;
  // Once the pointer has reached the card, leaving it closes the card at once.
  bool reached_card_ = false;
  // Where the pointer was when the first update waited.
  gfx::Point apex_;
  base::TimeTicks deadline_;
  base::RepeatingTimer poll_timer_;
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_HOVER_CARD_INTENT_H_
