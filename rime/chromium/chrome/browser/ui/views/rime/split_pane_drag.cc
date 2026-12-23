// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/split_pane_drag.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/time/time.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/rime/aside_metrics.h"
#include "chrome/browser/ui/views/rime/page_color.h"
#include "chrome/browser/ui/views/rime/split_pane_header_view.h"
#include "chrome/browser/ui/views/rime/split_tray_view.h"
#include "chrome/grit/generated_resources.h"
#include "components/favicon/content/content_favicon_driver.h"
#include "components/split_tabs/split_tab_id.h"
#include "components/tabs/public/tab_interface.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/aura/window.h"
#include "ui/base/class_property.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_animator.h"
#include "ui/compositor/scoped_layer_animation_settings.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/favicon_size.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/image/image_skia_rep.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "ui/gfx/text_utils.h"
#include "ui/views/style/typography.h"
#include "ui/views/style/typography_provider.h"
#include "ui/views/view.h"
#include "ui/views/view_targeter_delegate.h"
#include "ui/views/view_tracker.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace rime {

// Where the drag's state lives: on the window's root view, so the grips can
// find it whichever of them is made first. A class property's type needs
// linkage, so it is outside the unnamed namespace.
struct SplitPaneDragAnchor {
  base::WeakPtr<SplitPaneDrag> drag;
  views::ViewTracker toolbar_grip;
};

}  // namespace rime

DEFINE_UI_CLASS_PROPERTY_TYPE(rime::SplitPaneDragAnchor*)

namespace rime {

namespace {

using Anchor = SplitPaneDragAnchor;

DEFINE_OWNED_UI_CLASS_PROPERTY_KEY(SplitPaneDragAnchor, kSplitPaneDragAnchorKey)

// The grip: two columns of three dots.
constexpr float kGripDot = 2;
constexpr float kGripSpacing = 3;
constexpr float kGripWidth = 2 * kGripDot + kGripSpacing;
constexpr float kGripHeight = 3 * kGripDot + 2 * kGripSpacing;
constexpr gfx::SizeF kGripChipSize(16, 22);

// How far outside the pages a drop separates them.
constexpr int kSeparateOutset = 12;

// How much the lifted card shrinks, about the point it is held by: a little
// while it is held, and to about a tab's worth while it would come out of the
// split.
constexpr float kLiftScale = 0.98f;
constexpr float kSeparateScale = 0.5f;
constexpr float kSeparateOpacity = 0.7f;
// Where a drop to separate the pages ends: smaller still, and gone.
constexpr float kSeparatedScale = 0.3f;

// Room around a card for its shadow, and around the chip for its own.
constexpr int kShadowMargin = 40;
constexpr int kChipMargin = 12;
constexpr int kChipHeight = 26;
constexpr int kChipPadding = 10;

// How long each part of the drag animates, in milliseconds.
constexpr int kLiftMs = 150;
constexpr int kZoneMs = 180;
constexpr int kVeilMs = 120;
constexpr int kSwapMs = 220;
constexpr int kSnapBackMs = 200;
constexpr int kSeparateMs = 180;
// How long the drag stays over the pages after a swap, until they are laid
// out in their new places under it.
constexpr int kLandMs = 50;
// How long the lift waits for the page's snapshot.
constexpr int kSnapshotWaitMs = 150;

// Whether the drag animates: not when the system asks for less motion.
bool Animates() {
  return gfx::Animation::ShouldRenderRichAnimation();
}

base::TimeDelta Duration(int ms) {
  return Animates() ? base::Milliseconds(ms) : base::TimeDelta();
}

gfx::Transform ScaleAbout(const gfx::PointF& pivot, float scale) {
  gfx::Transform transform;
  transform.Translate(pivot.x(), pivot.y());
  transform.Scale(scale, scale);
  transform.Translate(-pivot.x(), -pivot.y());
  return transform;
}

gfx::Transform TranslateBy(const gfx::Vector2dF& offset) {
  gfx::Transform transform;
  transform.Translate(offset);
  return transform;
}

// Sets a layer's properties in `set`, animated over `duration` from where
// they are now, even mid-animation.
template <typename Setter>
void AnimateLayer(views::View* view,
                  base::TimeDelta duration,
                  gfx::Tween::Type tween,
                  Setter set) {
  if (!view || !view->layer()) {
    return;
  }
  ui::Layer* const layer = view->layer();
  ui::ScopedLayerAnimationSettings settings(layer->GetAnimator());
  settings.SetTransitionDuration(duration);
  settings.SetTweenType(tween);
  settings.SetPreemptionStrategy(
      ui::LayerAnimator::IMMEDIATELY_ANIMATE_TO_NEW_TARGET);
  set(layer);
}

Anchor* GetAnchor(const views::Widget* widget, bool create) {
  if (!widget) {
    return nullptr;
  }
  views::View* const root = const_cast<views::Widget*>(widget)->GetRootView();
  if (!root) {
    return nullptr;
  }
  Anchor* anchor = root->GetProperty(kSplitPaneDragAnchorKey);
  if (!anchor && create) {
    anchor = root->SetProperty(kSplitPaneDragAnchorKey,
                               std::make_unique<Anchor>());
  }
  return anchor;
}

class HostTargeterDelegate : public views::ViewTargeterDelegate {
 public:
  explicit HostTargeterDelegate(base::WeakPtr<SplitPaneDrag> drag)
      : drag_(std::move(drag)) {}

  bool DoesIntersectRect(const views::View* target,
                         const gfx::Rect& rect) const override {
    if (drag_) {
      if (const std::optional<gfx::Rect> row = drag_->GetToolbarRow();
          row && row->Contains(rect)) {
        return false;
      }
    }
    return views::ViewTargeterDelegate::DoesIntersectRect(target, rect);
  }

 private:
  const base::WeakPtr<SplitPaneDrag> drag_;
};

SkRRect MakeRRect(const gfx::RectF& rect, float radius) {
  return SkRRect::MakeRectXY(gfx::RectFToSkRect(rect), radius, radius);
}

// A view of the drag, on a layer of its own, painted once.
class DragPartView : public views::View {
 public:
  DragPartView() {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    SetCanProcessEventsWithinSubtree(false);
  }
};

// Where the dragged card was: the window's material shows through, with a
// frosted wash and a faint rim. It leaves the caption buttons, at `caption`
// in this view, as they are.
class SlotView : public DragPartView {
 public:
  SlotView(bool dark, const gfx::Rect& caption)
      : dark_(dark), caption_(caption) {}

  void OnPaint(gfx::Canvas* canvas) override {
    const SkColor tone = dark_ ? SK_ColorWHITE : SK_ColorBLACK;
    const gfx::RectF slot(GetLocalBounds());
    const float radius = kPagePanelCornerRadius;
    if (!caption_.IsEmpty()) {
      canvas->sk_canvas()->clipRect(gfx::RectToSkRect(caption_),
                                    SkClipOp::kDifference, true);
    }
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(SkColorSetA(tone, dark_ ? 0x08 : 0x06));
    canvas->sk_canvas()->drawRRect(MakeRRect(slot, radius), flags);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1);
    flags.setColor(SkColorSetA(tone, dark_ ? 0x17 : 0x12));
    gfx::RectF edge = slot;
    edge.Inset(0.5f);
    canvas->sk_canvas()->drawRRect(MakeRRect(edge, radius - 0.5f), flags);
  }

 private:
  const bool dark_;
  const gfx::Rect caption_;
};

// Over the page a drop would swap with: a soft veil and a faint rim, light
// on a dark page and dark on a light one. It leaves the caption buttons, at
// `caption` in this view, as they are.
class VeilView : public DragPartView {
 public:
  VeilView(bool dark_page, const gfx::Rect& caption)
      : dark_page_(dark_page), caption_(caption) {}

  void OnPaint(gfx::Canvas* canvas) override {
    const SkColor tone = dark_page_ ? SK_ColorWHITE : SK_ColorBLACK;
    const gfx::RectF card(GetLocalBounds());
    const float radius = kPagePanelCornerRadius;
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    {
      gfx::ScopedCanvas scoped(canvas);
      if (!caption_.IsEmpty()) {
        canvas->sk_canvas()->clipRect(gfx::RectToSkRect(caption_),
                                      SkClipOp::kDifference, true);
      }
      flags.setColor(SkColorSetA(tone, dark_page_ ? 0x1A : 0x0F));
      canvas->sk_canvas()->drawRRect(MakeRRect(card, radius), flags);
    }
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1);
    flags.setColor(SkColorSetA(tone, dark_page_ ? 0x33 : 0x1F));
    gfx::RectF edge = card;
    edge.Inset(0.5f);
    canvas->sk_canvas()->drawRRect(MakeRRect(edge, radius - 0.5f), flags);
  }

 private:
  const bool dark_page_;
  const gfx::Rect caption_;
};

// A page's card as it lifts: its header row, as the page's header shows it,
// and a snapshot of the page.
class CardView : public DragPartView {
 public:
  CardView(content::WebContents* contents,
           const ui::ColorProvider* provider,
           int header_height)
      : header_color_(GetSplitPaneHeaderColor(contents, provider)),
        header_height_(header_height),
        title_(contents->GetTitle()) {
    const std::optional<SkColor> background = contents->GetBackgroundColor();
    page_color_ = background ? SkColorSetA(*background, SK_AlphaOPAQUE)
                             : SK_ColorWHITE;
    if (auto* const driver =
            favicon::ContentFaviconDriver::FromWebContents(contents);
        driver && !driver->GetFavicon().IsEmpty()) {
      favicon_ = *driver->GetFavicon().ToImageSkia();
    }
  }

  void SetSnapshot(const gfx::ImageSkia& snapshot) {
    snapshot_ = snapshot;
    SchedulePaint();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const gfx::RectF card(GetLocalBounds());
    canvas->sk_canvas()->clipRRect(MakeRRect(card, kPagePanelCornerRadius),
                                   true);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(header_color_);
    canvas->DrawRect(gfx::RectF(0, 0, width(), header_height_), flags);
    const gfx::Rect page(0, header_height_, width(),
                         std::max(0, height() - header_height_));
    if (!snapshot_.isNull()) {
      canvas->DrawImageInt(snapshot_, 0, 0, snapshot_.width(),
                           snapshot_.height(), page.x(), page.y(),
                           page.width(), page.height(), true);
    } else {
      flags.setColor(page_color_);
      canvas->DrawRect(gfx::RectF(page), flags);
    }

    const SkColor foreground = GetPageColorForeground(header_color_);
    const float center = header_height_ / 2.0f;
    PaintSplitGrip(canvas, gfx::PointF(16.5f, center), foreground, false);
    int x = 31;
    if (!favicon_.isNull()) {
      canvas->DrawImageInt(favicon_, 0, 0, favicon_.width(), favicon_.height(),
                           x, std::round(center - gfx::kFaviconSize / 2.0f),
                           gfx::kFaviconSize, gfx::kFaviconSize, true);
    }
    x += gfx::kFaviconSize + 8;
    const gfx::FontList& font = views::TypographyProvider::Get().GetFont(
        views::style::CONTEXT_LABEL, views::style::STYLE_PRIMARY);
    canvas->DrawStringRectWithFlags(
        title_, font, SkColorSetA(foreground, 0xA6),
        gfx::Rect(x, 0, std::max(0, width() - 12 - x), header_height_),
        gfx::Canvas::NO_SUBPIXEL_RENDERING);
  }

 private:
  const SkColor header_color_;
  SkColor page_color_;
  const int header_height_;
  const std::u16string title_;
  gfx::ImageSkia favicon_;
  gfx::ImageSkia snapshot_;
};

// The lifted card's shadow, stronger than the cards' at rest, around `card`
// in this view.
class ShadowView : public DragPartView {
 public:
  explicit ShadowView(const gfx::Rect& card) : card_(card) {}

  void OnPaint(gfx::Canvas* canvas) override {
    const SkRRect rrect =
        MakeRRect(gfx::RectF(card_), kPagePanelCornerRadius);
    gfx::ScopedCanvas scoped(canvas);
    canvas->sk_canvas()->clipRRect(rrect, SkClipOp::kDifference, true);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(SK_ColorBLACK);
    flags.setLooper(gfx::CreateShadowDrawLooper(
        {gfx::ShadowValue(gfx::Vector2d(0, 2), 6,
                          SkColorSetA(SK_ColorBLACK, 0x3D)),
         gfx::ShadowValue(gfx::Vector2d(0, 10), 32,
                          SkColorSetA(SK_ColorBLACK, 0x3D))}));
    canvas->sk_canvas()->drawRRect(rrect, flags);
  }

 private:
  const gfx::Rect card_;
};

// The label by the pointer while a drop would separate the pages.
class ChipView : public DragPartView {
 public:
  ChipView(const ui::ColorProvider* provider)
      : text_(l10n_util::GetStringUTF16(IDS_SPLIT_TAB_SEPARATE_VIEWS)),
        font_(views::TypographyProvider::Get().GetFont(
            views::style::CONTEXT_LABEL,
            views::style::STYLE_PRIMARY)),
        background_(SkColorSetA(provider->GetColor(ui::kColorMenuBackground),
                                SK_AlphaOPAQUE)) {
    chip_width_ = gfx::GetStringWidth(text_, font_) + 2 * kChipPadding;
    SetSize(gfx::Size(chip_width_ + 2 * kChipMargin,
                      kChipHeight + 2 * kChipMargin));
  }

  int chip_width() const { return chip_width_; }

  void OnPaint(gfx::Canvas* canvas) override {
    const gfx::Rect chip(kChipMargin, kChipMargin, chip_width_, kChipHeight);
    const SkColor foreground = GetPageColorForeground(background_);
    const gfx::RectF chip_f(chip);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(background_);
    flags.setLooper(gfx::CreateShadowDrawLooper(
        {gfx::ShadowValue(gfx::Vector2d(0, 1), 3,
                          SkColorSetA(SK_ColorBLACK, 0x29)),
         gfx::ShadowValue(gfx::Vector2d(0, 4), 12,
                          SkColorSetA(SK_ColorBLACK, 0x1F))}));
    canvas->sk_canvas()->drawRRect(MakeRRect(chip_f, kChipHeight / 2.0f),
                                   flags);
    flags.setLooper(nullptr);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1);
    flags.setColor(SkColorSetA(foreground, 0x1A));
    gfx::RectF edge = chip_f;
    edge.Inset(0.5f);
    canvas->sk_canvas()->drawRRect(
        MakeRRect(edge, kChipHeight / 2.0f - 0.5f), flags);
    canvas->DrawStringRectWithFlags(
        text_, font_, foreground, chip,
        gfx::Canvas::TEXT_ALIGN_CENTER | gfx::Canvas::NO_SUBPIXEL_RENDERING);
  }

 private:
  const std::u16string text_;
  const gfx::FontList font_;
  const SkColor background_;
  int chip_width_ = 0;
};

}  // namespace

struct SplitPaneDrag::HiddenView {
  views::ViewTracker view;
  bool made_layer = false;
  float opacity = 1;
};

struct SplitPaneDrag::HiddenPage {
  base::WeakPtr<content::WebContents> contents;
  float opacity = 1;
};

SplitPanes::SplitPanes() = default;
SplitPanes::SplitPanes(const SplitPanes&) = default;
SplitPanes& SplitPanes::operator=(const SplitPanes&) = default;
SplitPanes::~SplitPanes() = default;

gfx::RectF GetSplitGripChipBounds(const gfx::PointF& center) {
  return gfx::RectF(center.x() - kGripChipSize.width() / 2,
                    center.y() - kGripChipSize.height() / 2,
                    kGripChipSize.width(), kGripChipSize.height());
}

void PaintSplitGrip(gfx::Canvas* canvas,
                    const gfx::PointF& center,
                    SkColor foreground,
                    bool hovered) {
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  if (hovered) {
    flags.setColor(SkColorSetA(foreground, 0x14));
    canvas->DrawRoundRect(GetSplitGripChipBounds(center),
                          kTabCloseButtonCornerRadius, flags);
  }
  flags.setColor(SkColorSetA(foreground, hovered ? 0x99 : 0x59));
  // A 2 DIP round dot is a smudge of half-lit pixels at 100%, so the dots
  // are round only where they have the pixels for it.
  const float dot_radius = canvas->image_scale() >= 2 ? kGripDot / 2 : 0.5f;
  const float left = std::round(center.x() - kGripWidth / 2);
  const float top = std::round(center.y() - kGripHeight / 2);
  for (int column = 0; column < 2; ++column) {
    for (int row = 0; row < 3; ++row) {
      const gfx::RectF dot(left + column * (kGripDot + kGripSpacing),
                           top + row * (kGripDot + kGripSpacing), kGripDot,
                           kGripDot);
      canvas->DrawRoundRect(dot, dot_radius, flags);
    }
  }
}

SplitPaneDrag::SplitPaneDrag(views::View* host, TabStripModel* tab_strip_model)
    : host_(host), tab_strip_model_(tab_strip_model) {
  catch_up_.SetTweenType(gfx::Tween::EASE_OUT);
  free_follow_.SetTweenType(gfx::Tween::EASE_IN_OUT);
  host_observation_.Observe(host);
  if (host->GetWidget()) {
    Register(host->GetWidget());
  }
}

SplitPaneDrag::~SplitPaneDrag() {
  StopTracking();
  Finish();
  if (host_->GetWidget()) {
    Unregister(host_->GetWidget());
  }
}

// static
SplitPaneDrag* SplitPaneDrag::ForView(const views::View* view) {
  Anchor* const anchor = GetAnchor(view ? view->GetWidget() : nullptr, false);
  return anchor ? anchor->drag.get() : nullptr;
}

// static
void SplitPaneDrag::SetToolbarGrip(views::Widget* widget, views::View* grip) {
  Anchor* const anchor = GetAnchor(widget, grip != nullptr);
  if (!anchor) {
    return;
  }
  anchor->toolbar_grip.SetView(grip);
  if (grip) {
    grip->SetVisible(anchor->drag && anchor->drag->HasPanes());
  }
}

void SplitPaneDrag::Register(views::Widget* widget) {
  if (Anchor* const anchor = GetAnchor(widget, true)) {
    anchor->drag = weak_factory_.GetWeakPtr();
  }
  UpdateToolbarGrip();
}

void SplitPaneDrag::Unregister(views::Widget* widget) {
  Anchor* const anchor = GetAnchor(widget, false);
  if (!anchor || anchor->drag.get() != this) {
    return;
  }
  anchor->drag = nullptr;
  if (views::View* const grip = anchor->toolbar_grip.view()) {
    grip->SetVisible(false);
  }
}

void SplitPaneDrag::UpdateToolbarGrip() {
  Anchor* const anchor = GetAnchor(host_->GetWidget(), false);
  if (!anchor || anchor->drag.get() != this) {
    return;
  }
  if (views::View* const grip = anchor->toolbar_grip.view()) {
    grip->SetVisible(panes_.has_value());
  }
}

void SplitPaneDrag::SetPanes(std::optional<SplitPanes> panes) {
  if (pressed_) {
    const bool still_there =
        panes && dragged_ &&
        (panes->contents[0] == dragged_.get() ||
         panes->contents[1] == dragged_.get()) &&
        other_ &&
        (panes->contents[0] == other_.get() ||
         panes->contents[1] == other_.get());
    if (!still_there) {
      // The split went away under the drag: nothing to glide back to.
      StopTracking();
      Finish();
      panes_ = std::move(panes);
      UpdateToolbarGrip();
      return;
    }
    dragged_index_ = panes->contents[0] == dragged_.get() ? 0 : 1;
  }
  panes_ = std::move(panes);
  UpdateToolbarGrip();
}

content::WebContents* SplitPaneDrag::GetActiveContents() const {
  return panes_ ? panes_->contents[panes_->active_index].get() : nullptr;
}

std::unique_ptr<views::ViewTargeterDelegate>
SplitPaneDrag::CreateHostTargeterDelegate() {
  return std::make_unique<HostTargeterDelegate>(weak_factory_.GetWeakPtr());
}

std::optional<gfx::Rect> SplitPaneDrag::GetToolbarRow() const {
  if (!panes_) {
    return std::nullopt;
  }
  const gfx::Rect& card = panes_->cards[panes_->active_index];
  return gfx::Rect(card.x(), card.y(), card.width(), panes_->header_height);
}

gfx::Rect SplitPaneDrag::GetCardInRoot(int index) const {
  views::Widget* const widget = host_->GetWidget();
  if (!panes_ || !widget || !widget->GetRootView()) {
    return gfx::Rect();
  }
  gfx::Rect rect = panes_->cards[index];
  return views::View::ConvertRectToTarget(host_, widget->GetRootView(), rect);
}

void SplitPaneDrag::Press(content::WebContents* contents,
                          const gfx::Point& screen_point) {
  // A drop still settling ends at once.
  StopTracking();
  Finish();
  views::Widget* const widget = host_->GetWidget();
  if (!panes_ || !contents || !widget || !widget->GetRootView()) {
    return;
  }
  int index;
  if (panes_->contents[0] == contents) {
    index = 0;
  } else if (panes_->contents[1] == contents) {
    index = 1;
  } else {
    return;
  }
  content::WebContents* const other = panes_->contents[1 - index];
  if (!other) {
    return;
  }
  pressed_ = true;
  moved_ = false;
  dragged_index_ = index;
  dragged_ = contents->GetWeakPtr();
  other_ = other->GetWeakPtr();
  press_point_ = screen_point;
  views::View::ConvertPointFromScreen(widget->GetRootView(), &press_point_);
  pointer_ = press_point_;

  // Both pages' snapshots, ready by the time the press turns into a drag:
  // the lifted card shows one, and a swap slides the other.
  for (int i = 0; i < 2; ++i) {
    snapshots_[i] = gfx::ImageSkia();
    snapshot_pending_[i] = false;
    content::WebContents* const page = panes_->contents[i];
    content::RenderWidgetHostView* const view =
        page ? page->GetRenderWidgetHostView() : nullptr;
    if (!view) {
      continue;
    }
    snapshot_pending_[i] = true;
    const float width = std::max(1, page->GetContainerBounds().width());
    view->CopyFromSurface(
        gfx::Rect(), gfx::Size(), base::Seconds(1),
        base::BindOnce(
            [](base::WeakPtr<SplitPaneDrag> drag, int index, float width,
               const content::CopyFromSurfaceResult& result) {
              if (!drag) {
                return;
              }
              gfx::ImageSkia image;
              if (result.has_value() && !result->bitmap.drawsNothing()) {
                // At the screen's density, so the snapshot stays sharp.
                image = gfx::ImageSkia(gfx::ImageSkiaRep(
                    result->bitmap, result->bitmap.width() / width));
              }
              drag->OnSnapshot(index, std::move(image));
            },
            weak_factory_.GetWeakPtr(), i, width));
  }
}

void SplitPaneDrag::Drag(const gfx::Point& screen_point) {
  if (!pressed_) {
    return;
  }
  if (!dragged_ || !other_ || !panes_) {
    StopTracking();
    Finish();
    return;
  }
  if (!dragging_) {
    gfx::Point point = screen_point;
    views::View::ConvertPointFromScreen(host_->GetWidget()->GetRootView(),
                                        &point);
    if (!views::View::ExceededDragThreshold(point - press_point_)) {
      return;
    }
    StartDrag();
    if (!dragging_) {
      return;
    }
  }
  Update(screen_point);
}

bool SplitPaneDrag::Release(const gfx::Point& screen_point) {
  if (!pressed_) {
    // A drag that was called off still isn't a click.
    const bool moved = moved_;
    moved_ = false;
    return moved;
  }
  const bool was_dragging = dragging_;
  moved_ = false;
  if (!was_dragging || !dragged_ || !other_ || !panes_) {
    StopTracking();
    Finish();
    return was_dragging;
  }
  Update(screen_point);
  Settle(zone_);
  return true;
}

void SplitPaneDrag::Cancel() {
  if (dragging_ && lifted_ && dragged_ && panes_) {
    Settle(Zone::kNone);
    return;
  }
  // A drop that is settling plays out; the grip that made it lets go of the
  // mouse after it.
  if (pressed_) {
    StopTracking();
    Finish();
  }
}

void SplitPaneDrag::StartDrag() {
  views::Widget* const widget = host_->GetWidget();
  if (!widget || !widget->GetRootView() || !widget->GetNativeView()) {
    StopTracking();
    Finish();
    return;
  }
  dragging_ = true;
  moved_ = true;
  zone_ = Zone::kNone;
  for (int i = 0; i < 2; ++i) {
    cards_[i] = GetCardInRoot(i);
  }
  BuildOverlay();

  widget_observation_.Observe(widget);
  if (aura::Window* const window = widget->GetNativeWindow()) {
    window->AddPreTargetHandler(this);
    event_widget_ = widget;
  }

  // The card lifts once the page's snapshot is in, so it never shows empty;
  // a page that gives none lifts with its background color.
  if (!snapshot_pending_[dragged_index_]) {
    Lift();
  } else {
    lift_timer_.Start(FROM_HERE, base::Milliseconds(kSnapshotWaitMs), this,
                      &SplitPaneDrag::Lift);
  }
}

void SplitPaneDrag::BuildOverlay() {
  views::Widget* const widget = host_->GetWidget();
  const ui::ColorProvider* const provider = host_->GetColorProvider();
  if (!provider) {
    return;
  }

  // A window of its own over the browser's, as the find bar is, so it can
  // draw over the pages.
  overlay_ = std::make_unique<views::Widget>();
  views::Widget::InitParams params(
      views::Widget::InitParams::CLIENT_OWNS_WIDGET,
      views::Widget::InitParams::TYPE_CONTROL);
  params.name = "RimeSplitPaneDrag";
  params.parent = widget->GetNativeView();
  params.opacity = views::Widget::InitParams::WindowOpacity::kTranslucent;
  params.activatable = views::Widget::InitParams::Activatable::kNo;
  params.accept_events = false;
  params.bounds = widget->GetRootView()->GetLocalBounds();
  overlay_->Init(std::move(params));
  auto* const contents =
      overlay_->SetContentsView(std::make_unique<views::View>());
  contents->SetCanProcessEventsWithinSubtree(false);

  const int d = dragged_index_;
  const gfx::Rect& slot = cards_[d];
  const gfx::Rect& other = cards_[1 - d];
  gfx::Rect caption = panes_->caption_buttons;
  if (!caption.IsEmpty()) {
    caption = views::View::ConvertRectToTarget(host_, widget->GetRootView(),
                                               caption);
  }
  auto local = [](gfx::Rect rect, const gfx::Rect& to) {
    rect.Offset(-to.OffsetFromOrigin());
    return rect;
  };
  const bool dark =
      color_utils::IsDark(provider->GetColor(ui::kColorFrameActive));
  const bool dark_page =
      color_utils::IsDark(GetSplitPaneHeaderColor(other_.get(), provider));
  const int header_height = panes_->header_height;

  auto add = [&](std::unique_ptr<views::View> view, views::View* parent,
                 const gfx::Rect& bounds) {
    view->SetBoundsRect(bounds);
    view->layer()->SetOpacity(0);
    return parent->AddChildView(std::move(view));
  };
  slot_view_ =
      add(std::make_unique<SlotView>(dark, local(caption, slot)), contents,
          slot);
  auto other_card = std::make_unique<CardView>(other_.get(), provider,
                                               header_height);
  other_card->SetSnapshot(snapshots_[1 - d]);
  other_card_view_ = add(std::move(other_card), contents, other);
  veil_view_ = add(std::make_unique<VeilView>(dark_page, local(caption, other)),
                   contents, other);

  const gfx::Rect all(widget->GetRootView()->size());
  follow_view_ = add(std::make_unique<DragPartView>(), contents, all);
  follow_view_->layer()->SetOpacity(1);
  lift_view_ = add(std::make_unique<DragPartView>(), follow_view_, all);
  lift_view_->layer()->SetOpacity(1);
  gfx::Rect shadow_bounds = slot;
  shadow_bounds.Outset(kShadowMargin);
  shadow_view_ =
      add(std::make_unique<ShadowView>(local(slot, shadow_bounds)), lift_view_,
          shadow_bounds);
  auto card =
      std::make_unique<CardView>(dragged_.get(), provider, header_height);
  card->SetSnapshot(snapshots_[d]);
  card_view_ = add(std::move(card), lift_view_, slot);

  auto chip = std::make_unique<ChipView>(provider);
  const gfx::Size chip_size = chip->size();
  chip_view_ = add(std::move(chip), contents, gfx::Rect(chip_size));

  overlay_->StackAtTop();
  overlay_->ShowInactive();
}

void SplitPaneDrag::OnSnapshot(int index, gfx::ImageSkia image) {
  snapshot_pending_[index] = false;
  snapshots_[index] = std::move(image);
  views::View* const view =
      index == dragged_index_ ? card_view_.get() : other_card_view_.get();
  if (view) {
    static_cast<CardView*>(view)->SetSnapshot(snapshots_[index]);
  }
  if (index == dragged_index_ && dragging_ && !lifted_) {
    Lift();
  }
}

void SplitPaneDrag::Lift() {
  lift_timer_.Stop();
  if (lifted_ || !dragging_ || !overlay_ || !card_view_) {
    return;
  }
  lifted_ = true;
  // The lifted card takes the real one's place in the same frame, then
  // rises off the window and catches up with the pointer.
  card_view_->layer()->SetOpacity(1);
  HideCard(dragged_index_);
  AnimateLayer(slot_view_, Duration(kLiftMs), gfx::Tween::EASE_OUT,
               [](ui::Layer* layer) { layer->SetOpacity(1); });
  ApplyLiftState(Duration(kLiftMs), gfx::Tween::EASE_OUT);
  lift_offset_ = gfx::Vector2dF(pointer_ - press_point_);
  catch_up_.SetSlideDuration(Duration(kLiftMs));
  if (Animates()) {
    catch_up_.Reset(0);
    catch_up_.Show();
  } else {
    catch_up_.Reset(1);
  }
  ApplyFollow();
}

void SplitPaneDrag::Update(const gfx::Point& screen_point) {
  views::Widget* const widget = host_->GetWidget();
  if (!widget || !widget->GetRootView()) {
    return;
  }
  pointer_ = screen_point;
  views::View::ConvertPointFromScreen(widget->GetRootView(), &pointer_);
  Zone zone = Zone::kNone;
  gfx::Rect pages = views::View::ConvertRectToTarget(
      host_, widget->GetRootView(), host_->GetLocalBounds());
  pages.Outset(kSeparateOutset);
  if (cards_[1 - dragged_index_].Contains(pointer_)) {
    zone = Zone::kSwap;
  } else if (!pages.Contains(pointer_)) {
    zone = Zone::kSeparate;
  }
  if (zone != zone_) {
    zone_ = zone;
    if (lifted_) {
      ApplyLiftState(Duration(kZoneMs), gfx::Tween::EASE_IN_OUT);
    }
    free_follow_.SetSlideDuration(Duration(kZoneMs));
    if (!Animates()) {
      free_follow_.Reset(zone == Zone::kSeparate ? 1 : 0);
    } else if (zone == Zone::kSeparate) {
      free_follow_.Show();
    } else {
      free_follow_.Hide();
    }
  }
  ApplyFollow();
}

void SplitPaneDrag::ApplyFollow() {
  if (!follow_view_ || !panes_) {
    return;
  }
  // Along the split the card follows the pointer one to one; across it, only
  // while it would come out of the split.
  const bool stacked = panes_->stacked;
  const float across_share = static_cast<float>(free_follow_.GetCurrentValue());
  auto follow = [&](const gfx::Vector2dF& offset) {
    const float along = stacked ? offset.y() : offset.x();
    const float across = (stacked ? offset.x() : offset.y()) * across_share;
    return stacked ? gfx::Vector2dF(across, along)
                   : gfx::Vector2dF(along, across);
  };
  // It moves with the pointer from the start, and closes the gap the pointer
  // made before the press became a drag as it lifts.
  gfx::Vector2dF shown = follow(gfx::Vector2dF(pointer_ - press_point_));
  gfx::Vector2dF gap = follow(lift_offset_);
  gap.Scale(1 - static_cast<float>(catch_up_.GetCurrentValue()));
  shown -= gap;
  shown_offset_ = shown;
  follow_view_->layer()->SetTransform(TranslateBy(shown));
  UpdateChip();
}

void SplitPaneDrag::ApplyLiftState(base::TimeDelta duration,
                                   gfx::Tween::Type tween) {
  const bool separating = zone_ == Zone::kSeparate;
  const gfx::Transform scale = ScaleAbout(
      gfx::PointF(press_point_), separating ? kSeparateScale : kLiftScale);
  AnimateLayer(lift_view_, duration, tween, [&](ui::Layer* layer) {
    layer->SetTransform(scale);
    layer->SetOpacity(separating ? kSeparateOpacity : 1);
  });
  AnimateLayer(shadow_view_, duration, tween, [&](ui::Layer* layer) {
    layer->SetOpacity(separating ? 0.5f : 1);
  });
  AnimateLayer(veil_view_, Duration(kVeilMs), gfx::Tween::EASE_IN_OUT,
               [&](ui::Layer* layer) {
                 layer->SetOpacity(zone_ == Zone::kSwap ? 1 : 0);
               });
  // The label comes in late, as the card shrinks clear of where it goes.
  AnimateLayer(chip_view_, Duration(separating ? kZoneMs : kVeilMs),
               separating ? gfx::Tween::EASE_IN : gfx::Tween::EASE_OUT,
               [&](ui::Layer* layer) { layer->SetOpacity(separating ? 1 : 0); });
}

void SplitPaneDrag::UpdateChip() {
  if (!chip_view_ || !overlay_) {
    return;
  }
  // Where the card would be while it comes out of the split, so the label
  // keeps clear of it.
  gfx::RectF ghost(cards_[dragged_index_]);
  ghost.Offset(shown_offset_);
  const gfx::PointF held = gfx::PointF(press_point_) + shown_offset_;
  ghost.Offset(-held.OffsetFromOrigin());
  ghost.Scale(kSeparateScale);
  ghost.Offset(held.OffsetFromOrigin());
  const gfx::Rect card = gfx::ToEnclosingRect(ghost);

  // Above the card when there is room, else below it, else beside it, always
  // inside the window and never over the card.
  const int width = static_cast<ChipView*>(chip_view_.get())->chip_width();
  constexpr int kGap = 8;
  gfx::Rect window(overlay_->GetRootView()->size());
  window.Inset(4);
  const int x = std::clamp(pointer_.x() - width / 2, window.x(),
                           std::max(window.x(), window.right() - width));
  const int side_y =
      std::clamp(pointer_.y() - kChipHeight / 2, window.y(),
                 std::max(window.y(), window.bottom() - kChipHeight));
  const std::array<gfx::Rect, 4> candidates = {
      gfx::Rect(x, card.y() - kGap - kChipHeight, width, kChipHeight),
      gfx::Rect(x, card.bottom() + kGap, width, kChipHeight),
      gfx::Rect(card.right() + kGap, side_y, width, kChipHeight),
      gfx::Rect(card.x() - kGap - width, side_y, width, kChipHeight),
  };
  gfx::Rect chip = candidates[0];
  bool placed = false;
  for (const gfx::Rect& candidate : candidates) {
    if (window.Contains(candidate) && !candidate.Intersects(card)) {
      chip = candidate;
      placed = true;
      break;
    }
  }
  if (!placed) {
    chip.AdjustToFit(window);
  }
  chip_view_->layer()->SetTransform(TranslateBy(
      gfx::Vector2dF(chip.x() - kChipMargin, chip.y() - kChipMargin)));
}

void SplitPaneDrag::StopTracking() {
  lift_timer_.Stop();
  if (event_widget_) {
    if (aura::Window* const window = event_widget_->GetNativeWindow()) {
      window->RemovePreTargetHandler(this);
    }
    event_widget_ = nullptr;
  }
  widget_observation_.Reset();
  catch_up_.Stop();
  free_follow_.Stop();
  pressed_ = false;
  dragging_ = false;
}

void SplitPaneDrag::Settle(Zone zone) {
  const bool lifted = lifted_;
  StopTracking();
  if (!lifted || !overlay_ || !panes_ || !dragged_ || !other_) {
    // Nothing on screen to animate.
    Finish();
    return;
  }
  const int d = dragged_index_;
  const gfx::Rect& slot = cards_[d];
  const gfx::Rect& other = cards_[1 - d];
  auto map = [](const gfx::Rect& from, const gfx::Rect& to) {
    gfx::Transform transform;
    transform.Translate(to.x(), to.y());
    transform.Scale(static_cast<float>(to.width()) / std::max(1, from.width()),
                    static_cast<float>(to.height()) /
                        std::max(1, from.height()));
    transform.Translate(-from.x(), -from.y());
    return transform;
  };
  auto fade_out = [](ui::Layer* layer) { layer->SetOpacity(0); };
  AnimateLayer(veil_view_, Duration(kVeilMs), gfx::Tween::EASE_OUT, fade_out);
  AnimateLayer(chip_view_, Duration(kVeilMs), gfx::Tween::EASE_OUT, fade_out);

  base::TimeDelta duration;
  switch (zone) {
    case Zone::kSwap: {
      // The two cards glide to each other's places; the swap is made once
      // they are there.
      other_card_view_->layer()->SetOpacity(1);
      HideCard(1 - d);
      duration = Duration(kSwapMs);
      const gfx::Tween::Type tween = gfx::Tween::FAST_OUT_SLOW_IN;
      const gfx::Transform to_other = map(slot, other);
      const gfx::Transform to_slot = map(other, slot);
      AnimateLayer(follow_view_, duration, tween,
                   [&](ui::Layer* layer) { layer->SetTransform(to_other); });
      AnimateLayer(lift_view_, duration, tween, [](ui::Layer* layer) {
        layer->SetTransform(gfx::Transform());
        layer->SetOpacity(1);
      });
      AnimateLayer(other_card_view_, duration, tween,
                   [&](ui::Layer* layer) { layer->SetTransform(to_slot); });
      AnimateLayer(shadow_view_, duration, tween, fade_out);
      AnimateLayer(slot_view_, duration, tween, fade_out);
      break;
    }
    case Zone::kSeparate: {
      // The split comes apart at once and the other page fills the window
      // under the card, which shrinks away.
      slot_view_->layer()->SetOpacity(0);
      ShowCards();
      Separate();
      duration = Duration(kSeparateMs);
      const gfx::Transform away = ScaleAbout(gfx::PointF(press_point_),
                                             kSeparatedScale);
      AnimateLayer(lift_view_, duration, gfx::Tween::EASE_IN,
                   [&](ui::Layer* layer) {
                     layer->SetTransform(away);
                     layer->SetOpacity(0);
                   });
      break;
    }
    case Zone::kNone: {
      // The card glides back to its place and settles into it.
      duration = Duration(kSnapBackMs);
      const gfx::Tween::Type tween = gfx::Tween::FAST_OUT_SLOW_IN;
      AnimateLayer(follow_view_, duration, tween, [](ui::Layer* layer) {
        layer->SetTransform(gfx::Transform());
      });
      AnimateLayer(lift_view_, duration, tween, [](ui::Layer* layer) {
        layer->SetTransform(gfx::Transform());
        layer->SetOpacity(1);
      });
      AnimateLayer(shadow_view_, duration, tween, fade_out);
      AnimateLayer(slot_view_, duration, tween, fade_out);
      break;
    }
  }
  if (zone == Zone::kSwap) {
    finish_timer_.Start(FROM_HERE, duration, this,
                        &SplitPaneDrag::CommitSwap);
    return;
  }
  if (duration.is_zero()) {
    Finish();
    return;
  }
  finish_timer_.Start(FROM_HERE, duration, this, &SplitPaneDrag::Finish);
}

void SplitPaneDrag::CommitSwap() {
  // The real pages show again before they move, as a page's window can't be
  // shown while it is see-through. The drag, which shows them where they
  // land, stays over them until they are laid out there.
  ShowCards();
  Swap();
  finish_timer_.Start(FROM_HERE, base::Milliseconds(kLandMs), this,
                      &SplitPaneDrag::Finish);
}

void SplitPaneDrag::Finish() {
  finish_timer_.Stop();
  lift_timer_.Stop();
  catch_up_.Reset(0);
  free_follow_.Reset(0);
  // The real cards show and the drag goes, in the same frame.
  ShowCards();
  slot_view_ = nullptr;
  other_card_view_ = nullptr;
  veil_view_ = nullptr;
  follow_view_ = nullptr;
  lift_view_ = nullptr;
  shadow_view_ = nullptr;
  card_view_ = nullptr;
  chip_view_ = nullptr;
  overlay_.reset();
  snapshots_ = {};
  snapshot_pending_ = {false, false};
  shown_offset_ = gfx::Vector2dF();
  lift_offset_ = gfx::Vector2dF();
  lifted_ = false;
  pressed_ = false;
  dragging_ = false;
  zone_ = Zone::kNone;
  dragged_ = nullptr;
  other_ = nullptr;
}

void SplitPaneDrag::HideCard(int index) {
  if (!panes_ || lifted_panes_[index]) {
    return;
  }
  lifted_panes_[index] = true;
  for (views::View* view :
       {panes_->page_views[index].get(), panes_->header_views[index].get()}) {
    if (!view) {
      continue;
    }
    auto hidden = std::make_unique<HiddenView>();
    hidden->view.SetView(view);
    if (!view->layer()) {
      view->SetPaintToLayer();
      view->layer()->SetFillsBoundsOpaquely(false);
      hidden->made_layer = true;
    }
    hidden->opacity = view->layer()->opacity();
    view->layer()->SetOpacity(0);
    hidden_views_.push_back(std::move(hidden));
  }
  // The page itself is a window of its own over the views.
  if (content::WebContents* const contents = panes_->contents[index];
      contents && contents->GetNativeView()) {
    auto hidden = std::make_unique<HiddenPage>();
    hidden->contents = contents->GetWeakPtr();
    ui::Layer* const layer = contents->GetNativeView()->layer();
    hidden->opacity = layer->opacity();
    layer->SetOpacity(0);
    hidden_pages_.push_back(std::move(hidden));
  }
  if (panes_->tray) {
    lifted_tray_.SetView(panes_->tray);
    panes_->tray->SetLiftedPanes(lifted_panes_);
  }
}

void SplitPaneDrag::ShowCards() {
  for (auto& hidden : hidden_views_) {
    views::View* const view = hidden->view.view();
    if (!view || !view->layer()) {
      continue;
    }
    if (hidden->made_layer) {
      view->DestroyLayer();
    } else {
      view->layer()->SetOpacity(hidden->opacity);
    }
  }
  hidden_views_.clear();
  for (auto& hidden : hidden_pages_) {
    if (hidden->contents && hidden->contents->GetNativeView()) {
      hidden->contents->GetNativeView()->layer()->SetOpacity(hidden->opacity);
    }
  }
  hidden_pages_.clear();
  lifted_panes_ = {false, false};
  if (auto* const tray =
          views::AsViewClass<SplitTrayView>(lifted_tray_.view())) {
    tray->SetLiftedPanes(lifted_panes_);
  }
  lifted_tray_.SetView(nullptr);
}

void SplitPaneDrag::Swap() {
  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(dragged_.get());
  if (!tab || !tab->GetSplit()) {
    return;
  }
  tab_strip_model_->ReverseTabsInSplit(*tab->GetSplit());
}

void SplitPaneDrag::Separate() {
  tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(dragged_.get());
  if (!tab || !tab->GetSplit()) {
    return;
  }
  const split_tabs::SplitTabId split_id = *tab->GetSplit();
  base::WeakPtr<content::WebContents> other = other_;
  tab_strip_model_->RemoveSplit(split_id);
  // The page that stays shows alone; the dragged one is its own tab beside it.
  if (other) {
    const int index = tab_strip_model_->GetIndexOfWebContents(other.get());
    if (index != TabStripModel::kNoTab) {
      tab_strip_model_->ActivateTabAt(index);
    }
  }
}

void SplitPaneDrag::AnimationProgressed(const gfx::Animation* animation) {
  if (dragging_) {
    ApplyFollow();
  }
}

void SplitPaneDrag::OnViewAddedToWidget(views::View* observed_view) {
  Register(observed_view->GetWidget());
}

void SplitPaneDrag::OnViewRemovedFromWidget(views::View* observed_view) {
  StopTracking();
  Finish();
  Unregister(observed_view->GetWidget());
}

void SplitPaneDrag::OnWidgetActivationChanged(views::Widget* widget,
                                              bool active) {
  if (!active) {
    Cancel();
  }
}

void SplitPaneDrag::OnWidgetDestroying(views::Widget* widget) {
  StopTracking();
  Finish();
}

void SplitPaneDrag::OnKeyEvent(ui::KeyEvent* event) {
  if (dragging_ && event->type() == ui::EventType::kKeyPressed &&
      event->key_code() == ui::VKEY_ESCAPE) {
    event->StopPropagation();
    Cancel();
  }
}

}  // namespace rime
