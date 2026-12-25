// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_TAB_MERGE_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_TAB_MERGE_H_

#include "base/timer/timer.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/class_property.h"
#include "ui/views/view_tracker.h"

namespace content {
class WebContents;
}

namespace gfx {
class Canvas;
class Point;
class Rect;
}  // namespace gfx

namespace views {
class View;
}

namespace rime {

// Set on a tab in the sidebar while a dragged tab is held over it: dropped
// there, the two make a split.
extern const ui::ClassProperty<bool>* const kSplitDropTargetKey;

// Paints the highlight of a tab with kSplitDropTargetKey, a teal wash and
// ring in the tab's shape. Does nothing for other tabs.
void PaintSplitDropTarget(gfx::Canvas* canvas, const views::View& tab);

// Making a split by dragging a tab onto another in the sidebar, as in Dia.
// Dragged into the middle of a tab, a tab holds there instead of moving past
// it; held for a moment, the tab under it lights up, and dropped then, the two
// make a split. Dragged further, past the other tab's middle, it moves past as
// before. Only one unpinned tab outside a split can be dragged onto another
// such tab; other drags move as they always have.
class SplitTabMerge {
 public:
  SplitTabMerge();
  SplitTabMerge(const SplitTabMerge&) = delete;
  SplitTabMerge& operator=(const SplitTabMerge&) = delete;
  ~SplitTabMerge();

  // Starts following a drag of `dragged`, the only tab dragged, or of several
  // tabs or a group with null.
  void Start(content::WebContents* dragged);

  // Called as the dragged tab moves, with its middle at `dragged_center`. The
  // tab under its middle, which isn't being dragged, is `target`, its view
  // `target_view` at `target_bounds`; both are null if there is none, or if
  // it isn't a single tab. `target_is_after` is whether the target comes
  // after the dragged tab's place in the list. Returns whether the dragged tab
  // should keep its place in the list rather than move past the target.
  bool Update(views::View* target_view,
              const tabs::TabInterface* target,
              const gfx::Rect& target_bounds,
              bool target_is_after,
              const gfx::Point& dragged_center);

  // Called on the drop. If a tab is lit, makes the split once the drag has
  // finished.
  void Drop();

  // Forgets the drag.
  void Reset();

 private:
  // Forgets the tab under the dragged one, and turns its light off.
  void ClearTarget();
  void Light();

  tabs::TabHandle dragged_;
  tabs::TabHandle target_;
  views::ViewTracker target_view_;
  base::OneShotTimer hold_timer_;
  bool lit_ = false;
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_TAB_MERGE_H_
