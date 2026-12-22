// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/update_badge.h"

#include <memory>

#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/scoped_observation.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/ui/rime/update_check.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/view.h"
#include "ui/views/view_observer.h"

namespace rime {
namespace {

constexpr int kDotDiameter = 7;
// The dot's distance in from the button's top right corner.
constexpr int kDotInset = 5;

class UpdateBadge : public views::View, public views::ViewObserver {
  METADATA_HEADER(UpdateBadge, views::View)

 public:
  explicit UpdateBadge(views::View* button) {
    SetCanProcessEventsWithinSubtree(false);
    observation_.Observe(button);
    subscription_ = UpdateCheck::Get()->AddUpdateCallback(base::BindRepeating(
        &UpdateBadge::UpdateVisibility, base::Unretained(this)));
    UpdateVisibility();
  }
  UpdateBadge(const UpdateBadge&) = delete;
  UpdateBadge& operator=(const UpdateBadge&) = delete;
  ~UpdateBadge() override = default;

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override {
    const bool dark = color_utils::IsDark(GetColorProvider()->GetColor(
        ui::kColorFrameActive));
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    // Rime's teal, lighter on a dark frame so it stands out.
    flags.setColor(dark ? SkColorSetRGB(0x5C, 0xB8, 0xD6)
                        : SkColorSetRGB(0x2A, 0x84, 0xA4));
    canvas->DrawCircle(gfx::RectF(GetLocalBounds()).CenterPoint(),
                       kDotDiameter / 2.0f, flags);
  }

  // views::ViewObserver:
  void OnViewBoundsChanged(views::View* observed_view) override {
    SetBounds(observed_view->width() - kDotInset - kDotDiameter, kDotInset,
              kDotDiameter, kDotDiameter);
  }

  void OnViewIsDeleting(views::View* observed_view) override {
    observation_.Reset();
  }

 private:
  void UpdateVisibility() {
    SetVisible(UpdateCheck::Get()->IsUpdateAvailable());
    if (parent()) {
      OnViewBoundsChanged(parent());
    }
  }

  base::ScopedObservation<views::View, views::ViewObserver> observation_{this};
  base::CallbackListSubscription subscription_;
};

BEGIN_METADATA(UpdateBadge)
END_METADATA

}  // namespace

void InstallUpdateBadge(views::View* menu_button) {
  menu_button->AddChildView(std::make_unique<UpdateBadge>(menu_button));
}

}  // namespace rime
