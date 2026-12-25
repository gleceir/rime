// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/split_tab_merge.h"

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/tabs/split_tab_metrics.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/prefs/pref_service.h"
#include "components/split_tabs/split_tab_visual_data.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/view.h"

namespace rime {

DEFINE_UI_CLASS_PROPERTY_KEY(bool, kSplitDropTargetKey, false)

namespace {

// How long the dragged tab is held over another before it lights up, a little
// longer than Dia's 300 ms so a slow reorder doesn't make a split by accident.
constexpr base::TimeDelta kHoldDelay = base::Milliseconds(400);

// How far the dragged tab's middle is into the other tab, as a share of its
// height from the side that faces the dragged tab's place. Before
// kLightDepth it only holds; from there to kHoldDepth it can light up; past
// kHoldDepth it moves past as usual. Once lit, it stays lit down to
// kUnlightDepth, so it doesn't flicker on the edge.
constexpr double kUnlightDepth = 0.08;
constexpr double kLightDepth = 0.15;
constexpr double kHoldDepth = 0.5;

bool CanSplit(const tabs::TabInterface* tab) {
  return tab && !tab->IsPinned() && !tab->IsSplit();
}

void MakeSplit(tabs::TabHandle dragged_handle, tabs::TabHandle target_handle) {
  tabs::TabInterface* const dragged = dragged_handle.Get();
  tabs::TabInterface* const target = target_handle.Get();
  if (!CanSplit(dragged) || !CanSplit(target) || dragged == target) {
    return;
  }
  BrowserWindowInterface* const browser = dragged->GetBrowserWindowInterface();
  if (!browser || browser != target->GetBrowserWindowInterface()) {
    return;
  }
  TabStripModel* const model = browser->GetTabStripModel();
  const int dragged_index = model->GetIndexOfTab(dragged);
  const int target_index = model->GetIndexOfTab(target);
  if (dragged_index == TabStripModel::kNoTab ||
      target_index == TabStripModel::kNoTab) {
    return;
  }
  // The split takes the place, group and pin of the tab it was dropped on,
  // and the dragged tab has focus in it.
  model->AddToNewSplit(
      {target_index, dragged_index},
      split_tabs::SplitTabVisualData(split_tabs::SplitTabLayout::kSideBySide),
      split_tabs::SplitTabCreatedSource::kDragAndDropTab);
  const int index = model->GetIndexOfTab(dragged);
  if (index != TabStripModel::kNoTab) {
    model->ActivateTabAt(index);
  }
}

}  // namespace

void PaintSplitDropTarget(gfx::Canvas* canvas, const views::View& tab) {
  if (!tab.GetProperty(kSplitDropTargetKey)) {
    return;
  }
  const ui::ColorProvider* const color_provider = tab.GetColorProvider();
  const bool dark =
      !color_provider ||
      color_utils::IsDark(color_provider->GetColor(ui::kColorFrameActive));
  // Rime's teal.
  const SkColor accent =
      dark ? SkColorSetRGB(0x5C, 0xB8, 0xD6) : SkColorSetRGB(0x2A, 0x84, 0xA4);
  const float radius =
      GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius);
  gfx::RectF bounds(tab.GetLocalBounds());

  cc::PaintFlags fill;
  fill.setAntiAlias(true);
  fill.setColor(SkColorSetA(accent, dark ? 0x33 : 0x29));
  canvas->DrawRoundRect(bounds, radius, fill);

  constexpr float kRingThickness = 1.5f;
  bounds.Inset(kRingThickness / 2);
  cc::PaintFlags ring;
  ring.setAntiAlias(true);
  ring.setStyle(cc::PaintFlags::kStroke_Style);
  ring.setStrokeWidth(kRingThickness);
  ring.setColor(accent);
  canvas->DrawRoundRect(bounds, radius - kRingThickness / 2, ring);
}

SplitTabMerge::SplitTabMerge() = default;

SplitTabMerge::~SplitTabMerge() {
  ClearTarget();
}

void SplitTabMerge::Start(content::WebContents* dragged) {
  Reset();
  tabs::TabInterface* const tab =
      dragged ? tabs::TabInterface::MaybeGetFromContents(dragged) : nullptr;
  // With the setting off, nothing is tracked and the drag reorders as before.
  if (CanSplit(tab) && Profile::FromBrowserContext(dragged->GetBrowserContext())
                           ->GetPrefs()
                           ->GetBoolean(prefs::kSplitDragMerge)) {
    dragged_ = tab->GetHandle();
  }
}

bool SplitTabMerge::Update(views::View* target_view,
                           const tabs::TabInterface* target,
                           const gfx::Rect& target_bounds,
                           bool target_is_after,
                           const gfx::Point& dragged_center) {
  const tabs::TabInterface* const dragged = dragged_.Get();
  if (!CanSplit(dragged) || !CanSplit(target) || !target_view ||
      target == dragged || target_bounds.height() <= 0) {
    ClearTarget();
    return false;
  }
  const int into = target_is_after
                       ? dragged_center.y() - target_bounds.y()
                       : target_bounds.bottom() - dragged_center.y();
  const double depth = static_cast<double>(into) / target_bounds.height();
  if (depth < 0 || depth >= kHoldDepth) {
    ClearTarget();
    return false;
  }
  const bool same_target = target_.Get() == target;
  if (depth < (same_target ? kUnlightDepth : kLightDepth)) {
    ClearTarget();
    return true;
  }
  if (!same_target) {
    ClearTarget();
    target_ = target->GetHandle();
    target_view_.SetView(target_view);
    hold_timer_.Start(FROM_HERE, kHoldDelay,
                      base::BindOnce(&SplitTabMerge::Light,
                                     base::Unretained(this)));
  }
  return true;
}

void SplitTabMerge::Drop() {
  if (lit_ && dragged_.Get() && target_.Get()) {
    // The drag is still finishing, and moves the tabs, so wait for it.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&MakeSplit, dragged_, target_));
  }
  Reset();
}

void SplitTabMerge::Reset() {
  ClearTarget();
  dragged_ = tabs::TabHandle();
}

void SplitTabMerge::ClearTarget() {
  hold_timer_.Stop();
  if (views::View* const view = target_view_.view(); view && lit_) {
    view->SetProperty(kSplitDropTargetKey, false);
    view->SchedulePaint();
  }
  target_view_.SetView(nullptr);
  target_ = tabs::TabHandle();
  lit_ = false;
}

void SplitTabMerge::Light() {
  views::View* const view = target_view_.view();
  if (!view || !target_.Get()) {
    ClearTarget();
    return;
  }
  lit_ = true;
  view->SetProperty(kSplitDropTargetKey, true);
  view->SchedulePaint();
}

}  // namespace rime
