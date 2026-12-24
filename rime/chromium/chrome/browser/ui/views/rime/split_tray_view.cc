// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/split_tray_view.h"

#include <vector>

#include "cc/paint/paint_flags.h"
#include "chrome/browser/ui/views/rime/page_color.h"
#include "chrome/browser/ui/views/rime/split_view_style.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"

namespace rime {

namespace {

SkRRect MakeRRect(const gfx::RectF& rect, float radius) {
  return SkRRect::MakeRectXY(gfx::RectFToSkRect(rect), radius, radius);
}

}  // namespace

SplitTrayView::SplitTrayView() {
  SetPaintToLayer();
  layer()->SetFillsBoundsOpaquely(false);
  SetCanProcessEventsWithinSubtree(false);
}

SplitTrayView::~SplitTrayView() = default;

void SplitTrayView::SetPanes(const gfx::Rect& first,
                             const gfx::Rect& second,
                             std::optional<int> active_index) {
  if (panes_[0] == first && panes_[1] == second &&
      active_index_ == active_index) {
    return;
  }
  panes_[0] = first;
  panes_[1] = second;
  active_index_ = active_index;
  SchedulePaint();
}

void SplitTrayView::SetLiftedPanes(const std::array<bool, 2>& lifted) {
  if (lifted_ == lifted) {
    return;
  }
  lifted_ = lifted;
  SchedulePaint();
}

void SplitTrayView::SetGlassPanes(const std::array<bool, 2>& glass) {
  if (glass_ == glass) {
    return;
  }
  glass_ = glass;
  SchedulePaint();
}

void SplitTrayView::OnPaint(gfx::Canvas* canvas) {
  const ui::ColorProvider* const color_provider = GetColorProvider();
  if (!color_provider) {
    return;
  }
  const SkColor edge_color = GetSplitPaneEdgeColor(*color_provider);
  for (size_t i = 0; i < panes_.size(); ++i) {
    if (panes_[i].IsEmpty() || lifted_[i]) {
      continue;
    }
    const bool active = active_index_ == static_cast<int>(i);
    const gfx::RectF pane(panes_[i]);
    const SkRRect pane_rrect = MakeRRect(pane, kSplitPaneCornerRadius);

    // A glass new tab page's card is the window material, darkened as the
    // page panel darkens it for the new tab page alone.
    if (glass_[i]) {
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setColor(GetGlassPageTint(color_utils::IsDark(
          color_provider->GetColor(ui::kColorFrameActive))));
      canvas->sk_canvas()->drawRRect(pane_rrect, flags);
    }

    // The card itself stays clear: where its page is translucent, as on the
    // new tab page, the shadow would show through it. Nothing covers the
    // pixels on a translucent card's edge either, so there the shadow keeps a
    // pixel clear of the card, or its darkest part would ring the corners.
    {
      gfx::ScopedCanvas scoped_canvas(canvas);
      gfx::RectF clear = pane;
      float clear_radius = kSplitPaneCornerRadius;
      if (glass_[i]) {
        clear.Outset(1);
        clear_radius += 1;
      }
      canvas->sk_canvas()->clipRRect(MakeRRect(clear, clear_radius),
                                     SkClipOp::kDifference, true);

      std::vector<gfx::ShadowValue> shadows;
      for (const SplitPaneShadow& layer :
           GetSplitPaneShadows(*color_provider, active)) {
        shadows.emplace_back(gfx::Vector2d(0, layer.y), layer.blur,
                             SkColorSetA(SK_ColorBLACK, layer.alpha));
      }
      cc::PaintFlags shadow_flags;
      shadow_flags.setAntiAlias(true);
      shadow_flags.setColor(SK_ColorBLACK);
      shadow_flags.setLooper(gfx::CreateShadowDrawLooper(shadows));
      canvas->sk_canvas()->drawRRect(pane_rrect, shadow_flags);
    }

    if (SkColorGetA(edge_color)) {
      gfx::RectF edge = pane;
      edge.Outset(1);
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setColor(edge_color);
      canvas->sk_canvas()->drawDRRect(
          MakeRRect(edge, kSplitPaneCornerRadius + 1), pane_rrect, flags);
    }
  }
}

BEGIN_METADATA(SplitTrayView)
END_METADATA

}  // namespace rime
