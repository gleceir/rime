// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/hover_card_intent.h"

#include "base/auto_reset.h"
#include "base/location.h"
#include "chrome/browser/ui/views/rime/hover_card_extras_view.h"
#include "chrome/browser/ui/views/tabs/hovercard/hover_card_anchor_target.h"
#include "chrome/browser/ui/views/tabs/hovercard/tab_hover_card_bubble_view.h"
#include "chrome/browser/ui/views/tabs/hovercard/tab_hover_card_controller.h"
#include "ui/display/screen.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace rime {
namespace {

// How often the pointer is sampled while an update waits.
constexpr base::TimeDelta kPollInterval = base::Milliseconds(20);

// Slack around the triangle, so a pointer that wobbles along its edge, or
// sits right where it left the tab, still counts as heading for the card.
constexpr float kTolerance = 4.0f;

gfx::Point GetCursor() {
  display::Screen* screen = display::Screen::Get();
  return screen ? screen->GetCursorScreenPoint() : gfx::Point();
}

float Cross(const gfx::PointF& a, const gfx::PointF& b, const gfx::PointF& c) {
  return (b.x() - a.x()) * (c.y() - a.y()) - (b.y() - a.y()) * (c.x() - a.x());
}

bool InTriangle(const gfx::PointF& p,
                const gfx::PointF& a,
                const gfx::PointF& b,
                const gfx::PointF& c) {
  const float d1 = Cross(a, b, p);
  const float d2 = Cross(b, c, p);
  const float d3 = Cross(c, a, p);
  const bool has_negative = d1 < 0 || d2 < 0 || d3 < 0;
  const bool has_positive = d1 > 0 || d2 > 0 || d3 > 0;
  return !(has_negative && has_positive);
}

bool IsInteractive(const TabHoverCardBubbleView* card) {
  const HoverCardExtrasView* extras = card ? card->rime_extras() : nullptr;
  return extras && extras->actions_enabled();
}

bool IsCardShowing(const views::View* card) {
  return card && card->GetWidget() && card->GetWidget()->IsVisible() &&
         !card->GetWidget()->IsClosed();
}

}  // namespace

HoverCardIntent::HoverCardIntent(TabHoverCardController* controller)
    : controller_(controller) {}

HoverCardIntent::~HoverCardIntent() = default;

// static
bool HoverCardIntent::IsPointerOverCard(const TabHoverCardBubbleView* card) {
  if (!IsCardShowing(card) || !IsInteractive(card)) {
    return false;
  }
  return card->GetBoundsInScreen().Contains(GetCursor());
}

bool HoverCardIntent::ShouldDefer(HoverCardUpdateType update_type,
                                  HoverCardAnchorTarget* current,
                                  HoverCardAnchorTarget* next,
                                  TabHoverCardBubbleView* card) {
  // A change to the shown tab's data only refreshes the card: any wait goes
  // on.
  if (applying_ || update_type == HoverCardUpdateType::kTabDataChanged) {
    return false;
  }
  // Only pointer moves wait. Clicks, keys, focus, tab removal and animations
  // act at once, and so does returning to the card's own tab.
  if (update_type != HoverCardUpdateType::kHover || !current ||
      next == current || !IsCardShowing(card)) {
    Reset();
    return false;
  }

  const gfx::Point cursor = GetCursor();
  const bool over_card =
      IsInteractive(card) && card->GetBoundsInScreen().Contains(cursor);

  if (!deferring_) {
    deferring_ = true;
    reached_card_ = false;
    apex_ = cursor;
    deadline_ = base::TimeTicks::Now() + kGracePeriod;
    card_.SetView(card);
  } else if (!over_card &&
             (reached_card_ || base::TimeTicks::Now() >= deadline_ ||
              !IsInSafeTriangle(cursor, card))) {
    // The pointer has turned away, or came back from the card onto another
    // tab: act on this update now.
    Reset();
    return false;
  }

  SetPending(over_card ? nullptr : next);
  if (!poll_timer_.IsRunning()) {
    poll_timer_.Start(FROM_HERE, kPollInterval, this, &HoverCardIntent::Poll);
  }
  return true;
}

void HoverCardIntent::Reset() {
  poll_timer_.Stop();
  deferring_ = false;
  reached_card_ = false;
  pending_ = nullptr;
  pending_view_.SetView(nullptr);
  card_.SetView(nullptr);
}

void HoverCardIntent::Poll() {
  views::View* const card = card_.view();
  if (!deferring_ || !IsCardShowing(card)) {
    Reset();
    return;
  }

  const gfx::Point cursor = GetCursor();
  const auto* bubble = static_cast<const TabHoverCardBubbleView*>(card);
  if (IsInteractive(bubble) && card->GetBoundsInScreen().Contains(cursor)) {
    // Resting on the card. Whatever tab the pointer crossed on its way here
    // is no longer hovered, so leaving the card just closes it.
    reached_card_ = true;
    SetPending(nullptr);
    return;
  }

  if (!reached_card_ && base::TimeTicks::Now() < deadline_ &&
      IsInSafeTriangle(cursor, card)) {
    return;
  }

  Apply();
}

void HoverCardIntent::Apply() {
  HoverCardAnchorTarget* const target =
      pending_view_.view() ? pending_.get() : nullptr;
  Reset();
  base::AutoReset<bool> applying(&applying_, true);
  controller_->UpdateHoverCard(target, HoverCardUpdateType::kHover);
}

void HoverCardIntent::SetPending(HoverCardAnchorTarget* target) {
  pending_ = target;
  pending_view_.SetView(target ? target->GetView() : nullptr);
}

bool HoverCardIntent::IsInSafeTriangle(const gfx::Point& point,
                                       const views::View* card) const {
  gfx::RectF rect(card->GetBoundsInScreen());
  rect.Outset(kTolerance);
  const gfx::PointF p(point);
  const gfx::PointF apex(apex_);
  if ((p - apex).Length() <= kTolerance) {
    return true;
  }

  // The card's edge that faces where the pointer left the tab.
  gfx::PointF b;
  gfx::PointF c;
  if (apex.x() <= rect.x()) {
    b = rect.origin();
    c = rect.bottom_left();
  } else if (apex.x() >= rect.right()) {
    b = rect.top_right();
    c = rect.bottom_right();
  } else if (apex.y() <= rect.y()) {
    b = rect.origin();
    c = rect.top_right();
  } else if (apex.y() >= rect.bottom()) {
    b = rect.bottom_left();
    c = rect.bottom_right();
  } else {
    // The pointer left the tab already over the card.
    return rect.Contains(p);
  }
  return InTriangle(p, apex, b, c);
}

}  // namespace rime
