// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/caption_color.h"

#include "ui/base/class_property.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"
#include "ui/views/window/non_client_view.h"

namespace rime {

namespace {

// The override, as the color's bits, on the widget's root view. A color the
// caption buttons can take is never fully transparent, so 0 is none.
DEFINE_UI_CLASS_PROPERTY_KEY(int, kCaptionButtonColorKey, 0)

}  // namespace

std::optional<SkColor> GetCaptionButtonColorOverride(
    const views::Widget* widget) {
  if (!widget || !widget->GetRootView()) {
    return std::nullopt;
  }
  const int color = widget->GetRootView()->GetProperty(kCaptionButtonColorKey);
  if (!color) {
    return std::nullopt;
  }
  return static_cast<SkColor>(color);
}

void SetCaptionButtonColorOverride(views::Widget* widget,
                                   std::optional<SkColor> color) {
  if (!widget || !widget->GetRootView()) {
    return;
  }
  const int value = color ? static_cast<int>(*color) : 0;
  views::View* const root = widget->GetRootView();
  if (root->GetProperty(kCaptionButtonColorKey) == value) {
    return;
  }
  root->SetProperty(kCaptionButtonColorKey, value);
  // The caption buttons belong to the frame view.
  if (widget->non_client_view() && widget->non_client_view()->frame_view()) {
    widget->non_client_view()->frame_view()->SchedulePaint();
    for (views::View* child :
         widget->non_client_view()->frame_view()->children()) {
      child->SchedulePaint();
      for (views::View* button : child->children()) {
        button->SchedulePaint();
      }
    }
  }
}

}  // namespace rime
