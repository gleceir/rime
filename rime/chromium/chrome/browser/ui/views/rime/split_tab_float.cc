// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/split_tab_float.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/functional/callback_helpers.h"
#include "base/memory/ptr_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/ui/tabs/tab_style.h"
#include "chrome/browser/ui/views/rime/split_tab_float_property.h"
#include "chrome/browser/ui/views/tabs/common/tab_view.h"
#include "chrome/browser/ui/views/tabs/tab.h"
#include "chrome/browser/ui/views/tabs/tab_style_views.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_animation_element.h"
#include "ui/compositor/layer_animator.h"
#include "ui/compositor/layer_textured.h"
#include "ui/compositor/paint_recorder.h"
#include "ui/compositor/scoped_layer_animation_settings.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "ui/views/view.h"
#include "ui/views/view_utils.h"

namespace rime {

namespace {

// Room around the chip for its shadow.
constexpr int kShadowMargin = 24;
constexpr base::TimeDelta kLiftDuration = base::Milliseconds(140);
constexpr base::TimeDelta kLandDuration = base::Milliseconds(180);

// Past the ends of the split, and across it, the chip follows the pointer
// only this much of the way, and no more than `kMaxGive` pixels.
constexpr float kGive = 0.3f;
constexpr int kMaxGive = 5;

int WithGive(int offset, int min, int max) {
  if (offset < min) {
    return min -
           std::min(kMaxGive, static_cast<int>((min - offset) * kGive));
  }
  if (offset > max) {
    return max +
           std::min(kMaxGive, static_cast<int>((offset - max) * kGive));
  }
  return offset;
}

// Where the view's layout puts it, in screen coordinates, leaving out the
// transform the float gives it.
gfx::Point ScreenOrigin(const views::View* view) {
  gfx::Point origin = view->GetMirroredPosition();
  if (view->parent()) {
    views::View::ConvertPointToScreen(view->parent(), &origin);
  }
  return origin;
}

SkPath GetChipPath(const views::View* view) {
  SkPath chip;
  if (const auto* tab = views::AsViewClass<Tab>(view)) {
    chip = tab->tab_style_views()->GetPath(
        TabStyle::PathType::kHighlight, 1.0f,
        {.render_units = TabStyle::RenderUnits::kDips});
  } else if (const auto* tab_view = views::AsViewClass<TabView>(view)) {
    chip = tab_view->GetPath();
  }
  if (chip.isEmpty()) {
    chip = SkPath::Rect(gfx::RectToSkRect(view->GetLocalBounds()));
  }
  return chip;
}

void SetLayerTransform(ui::Layer* layer,
                       const gfx::Transform& transform,
                       base::TimeDelta duration) {
  if (duration.is_zero()) {
    layer->GetAnimator()->StopAnimatingProperty(
        ui::LayerAnimationElement::TRANSFORM);
    layer->SetTransform(transform);
    return;
  }
  ui::ScopedLayerAnimationSettings settings(layer->GetAnimator());
  settings.SetPreemptionStrategy(
      ui::LayerAnimator::IMMEDIATELY_ANIMATE_TO_NEW_TARGET);
  settings.SetTransitionDuration(duration);
  settings.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
  layer->SetTransform(transform);
}

void SetLayerOpacity(ui::Layer* layer, float opacity, base::TimeDelta duration) {
  if (duration.is_zero()) {
    layer->SetOpacity(opacity);
    return;
  }
  ui::ScopedLayerAnimationSettings settings(layer->GetAnimator());
  settings.SetPreemptionStrategy(
      ui::LayerAnimator::IMMEDIATELY_ANIMATE_TO_NEW_TARGET);
  settings.SetTransitionDuration(duration);
  settings.SetTweenType(gfx::Tween::FAST_OUT_SLOW_IN);
  layer->SetOpacity(opacity);
}

// Makes the halves pills of their own, or one shared pill again.
void SetHalvesApart(views::View* view, bool apart) {
  if (view && view->GetProperty(kSplitHalvesApartKey) != apart) {
    view->SetProperty(kSplitHalvesApartKey, apart);
    view->SchedulePaint();
  }
}

base::TimeDelta Duration(base::TimeDelta duration) {
  return gfx::Animation::ShouldRenderRichAnimation() ? duration
                                                     : base::TimeDelta();
}

}  // namespace

// static
std::unique_ptr<SplitTabFloat> SplitTabFloat::Create(
    views::View* tab_view,
    views::View* other_view,
    const gfx::Point& grab_in_screen,
    const gfx::Rect& split_bounds,
    bool along_x) {
  if (!tab_view || !tab_view->GetWidget() || tab_view->size().IsEmpty()) {
    return nullptr;
  }
  // The chip is the half's own pill.
  SetHalvesApart(tab_view, true);
  SetHalvesApart(other_view, true);
  return base::WrapUnique(new SplitTabFloat(
      tab_view, other_view, GetChipPath(tab_view), grab_in_screen,
      split_bounds, along_x));
}

SplitTabFloat::SplitTabFloat(views::View* tab_view,
                             views::View* other_view,
                             const SkPath& chip,
                             const gfx::Point& grab_in_screen,
                             const gfx::Rect& split_bounds,
                             bool along_x)
    : view_(tab_view),
      other_view_(other_view),
      chip_(chip),
      grab_(grab_in_screen),
      start_origin_(ScreenOrigin(tab_view)),
      start_chip_(gfx::ToEnclosingRect(gfx::SkRectToRectF(chip.getBounds())) +
                  start_origin_.OffsetFromOrigin()),
      split_bounds_(split_bounds),
      along_x_(along_x),
      target_origin_(start_origin_) {
  const ui::ColorProvider* const color_provider = view_->GetColorProvider();
  const SkColor frame_color =
      color_provider ? color_provider->GetColor(ui::kColorFrameActive)
                     : SK_ColorBLACK;
  dark_ = color_utils::IsDark(frame_color);
  backing_color_ = SkColorSetA(frame_color, SK_AlphaOPAQUE);

  shadow_ = std::make_unique<ui::LayerTextured>();
  shadow_->set_delegate(this);
  shadow_->SetFillsBoundsOpaquely(false);
  gfx::Rect shadow_bounds = view_->GetLocalBounds();
  shadow_bounds.Outset(kShadowMargin);
  shadow_->SetBounds(gfx::Rect(shadow_bounds.size()));
  shadow_->SetOpacity(0);
  view_->AddLayerToRegion(shadow_.get(), views::LayerRegion::kBelow);
  observation_.Observe(view_);

  UpdateTransforms(/*animate=*/false);
  SetLayerOpacity(shadow_.get(), 1, Duration(kLiftDuration));
}

SplitTabFloat::~SplitTabFloat() {
  // A landed chip is already in its place, and another float may hold the
  // view by now.
  if (view_ && view_->layer() && !landing_) {
    SetLayerTransform(view_->layer(), gfx::Transform(), base::TimeDelta());
  }
  Detach();
}

void SplitTabFloat::MoveTo(const gfx::Point& point_in_screen) {
  const gfx::Vector2d offset = point_in_screen - grab_;
  // Held to the split along it, with a little give past its ends, and across
  // it.
  const int along = along_x_ ? offset.x() : offset.y();
  const int across = along_x_ ? offset.y() : offset.x();
  const int min = along_x_ ? split_bounds_.x() - start_chip_.x()
                           : split_bounds_.y() - start_chip_.y();
  const int max = along_x_ ? split_bounds_.right() - start_chip_.right()
                           : split_bounds_.bottom() - start_chip_.bottom();
  const int moved_along = WithGive(along, min, std::max(min, max));
  const int moved_across = WithGive(across, 0, 0);
  target_origin_ = start_origin_ + (along_x_
                                        ? gfx::Vector2d(moved_along, moved_across)
                                        : gfx::Vector2d(moved_across, moved_along));
  UpdateTransforms(/*animate=*/false);
}

// static
void SplitTabFloat::Land(std::unique_ptr<SplitTabFloat> self) {
  if (!self || !self->view_ || !gfx::Animation::ShouldRenderRichAnimation()) {
    return;
  }
  self->landing_ = true;
  self->UpdateTransforms(/*animate=*/true);
  SetLayerOpacity(self->shadow_.get(), 0, kLandDuration);
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::DoNothingWithBoundArgs(std::move(self)),
      kLandDuration + base::Milliseconds(20));
}

void SplitTabFloat::UpdateTransforms(bool animate) {
  if (!view_ || !view_->layer()) {
    return;
  }
  gfx::Transform transform;
  if (!landing_) {
    const gfx::Vector2d delta = target_origin_ - ScreenOrigin(view_);
    transform.Translate(delta.x(), delta.y());
  }
  gfx::Transform shadow_transform = transform;
  shadow_transform.Translate(-kShadowMargin, -kShadowMargin);

  const base::TimeDelta duration =
      animate ? Duration(kLandDuration) : base::TimeDelta();
  SetLayerTransform(view_->layer(), transform, duration);
  SetLayerTransform(shadow_.get(), shadow_transform, duration);
}

void SplitTabFloat::Detach() {
  observation_.Reset();
  SetHalvesApart(view_, false);
  SetHalvesApart(other_view_.view(), false);
  other_view_.SetView(nullptr);
  if (view_ && shadow_) {
    view_->RemoveLayerFromRegions(shadow_.get());
  }
  view_ = nullptr;
  if (shadow_) {
    shadow_->set_delegate(nullptr);
    shadow_.reset();
  }
}

void SplitTabFloat::OnViewBoundsChanged(views::View* observed_view) {
  // Keeps the chip under the pointer while the view moves to the other side.
  if (!landing_) {
    UpdateTransforms(/*animate=*/false);
  }
}

void SplitTabFloat::OnViewIsDeleting(views::View* observed_view) {
  Detach();
}

void SplitTabFloat::OnPaintLayer(const ui::PaintContext& context) {
  ui::PaintRecorder recorder(context, shadow_->size());
  gfx::Canvas* const canvas = recorder.canvas();
  const SkPath chip = chip_.makeOffset(kShadowMargin, kShadowMargin);
  // The chip's fill may be translucent, so it gets a backing of the window's
  // color, to keep what it passes over from showing through.
  {
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(backing_color_);
    canvas->DrawPath(chip, flags);
  }
  canvas->sk_canvas()->clipPath(chip, SkClipOp::kDifference, true);

  const std::vector<gfx::ShadowValue> shadows =
      dark_ ? std::vector<gfx::ShadowValue>{
                  gfx::ShadowValue(gfx::Vector2d(0, 1), 3,
                                   SkColorSetA(SK_ColorBLACK, 0x3D)),
                  gfx::ShadowValue(gfx::Vector2d(0, 4), 12,
                                   SkColorSetA(SK_ColorBLACK, 0x2E))}
            : std::vector<gfx::ShadowValue>{
                  gfx::ShadowValue(gfx::Vector2d(0, 1), 3,
                                   SkColorSetA(SK_ColorBLACK, 0x1A)),
                  gfx::ShadowValue(gfx::Vector2d(0, 4), 12,
                                   SkColorSetA(SK_ColorBLACK, 0x14))};
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(SK_ColorBLACK);
  flags.setLooper(gfx::CreateShadowDrawLooper(shadows));
  canvas->DrawPath(chip, flags);
}

}  // namespace rime
