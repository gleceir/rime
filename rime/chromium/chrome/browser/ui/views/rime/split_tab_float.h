// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_TAB_FLOAT_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_TAB_FLOAT_H_

#include <memory>

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkPath.h"
#include "ui/compositor/layer_delegate.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/views/view_observer.h"
#include "ui/views/view_tracker.h"

namespace ui {
class Layer;
}

namespace views {
class View;
}

namespace rime {

// One half of a split in the tab row or the sidebar, floated by holding the
// pointer down on it: its chip lifts on a soft shadow and follows the pointer
// along the split, held to it, with a little give past its ends and across.
// The half's view stays in the tab strip and moves to the other side when the
// halves swap; the float keeps the chip under the pointer while it does.
class SplitTabFloat : public views::ViewObserver, public ui::LayerDelegate {
 public:
  // Floats `tab_view`, a horizontal tab or a sidebar tab, grabbed at
  // `grab_in_screen`; `other_view` is the split's other half. While it
  // floats, both halves are pills of their own. `split_bounds` holds both
  // halves, in screen coordinates; the halves sit side by side along x when
  // `along_x`. Returns null when the view can't float.
  static std::unique_ptr<SplitTabFloat> Create(views::View* tab_view,
                                               views::View* other_view,
                                               const gfx::Point& grab_in_screen,
                                               const gfx::Rect& split_bounds,
                                               bool along_x);

  SplitTabFloat(const SplitTabFloat&) = delete;
  SplitTabFloat& operator=(const SplitTabFloat&) = delete;
  // Puts the chip back at once.
  ~SplitTabFloat() override;

  // Follows the pointer.
  void MoveTo(const gfx::Point& point_in_screen);

  // Glides the chip back into its place, and goes once it is there.
  static void Land(std::unique_ptr<SplitTabFloat> self);

 private:
  SplitTabFloat(views::View* tab_view,
                views::View* other_view,
                const SkPath& chip,
                const gfx::Point& grab_in_screen,
                const gfx::Rect& split_bounds,
                bool along_x);

  // Sets the chip's and the shadow's transforms for the chip to be at
  // `target_origin_`, or in its place when landing, which glides there.
  void UpdateTransforms(bool animate);
  void Detach();

  // views::ViewObserver:
  void OnViewBoundsChanged(views::View* observed_view) override;
  void OnViewIsDeleting(views::View* observed_view) override;

  // ui::LayerDelegate:
  void OnPaintLayer(const ui::PaintContext& context) override;
  void OnDeviceScaleFactorChanged(float old_device_scale_factor,
                                  float new_device_scale_factor) override {}

  raw_ptr<views::View> view_;
  views::ViewTracker other_view_;
  // The chip, in the view's coordinates.
  const SkPath chip_;
  const gfx::Point grab_;
  // Where the view was when it floated, and the chip then, in screen
  // coordinates.
  const gfx::Point start_origin_;
  const gfx::Rect start_chip_;
  const gfx::Rect split_bounds_;
  const bool along_x_;
  // Where the view's origin should show, in screen coordinates.
  gfx::Point target_origin_;
  bool landing_ = false;
  bool dark_ = false;
  SkColor backing_color_ = SK_ColorBLACK;
  std::unique_ptr<ui::Layer> shadow_;
  base::ScopedObservation<views::View, views::ViewObserver> observation_{
      this};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_TAB_FLOAT_H_
