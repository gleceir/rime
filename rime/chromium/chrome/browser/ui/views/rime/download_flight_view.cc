// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/download_flight_view.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/icon_loader.h"
#include "chrome/browser/icon_manager.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/actions/chrome_action_id.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/toolbar/overflow_button.h"
#include "chrome/browser/ui/views/toolbar/pinned_action_toolbar_button.h"
#include "chrome/browser/ui/views/toolbar/pinned_toolbar_actions_container.h"
#include "chrome/browser/ui/views/toolbar/toolbar_view.h"
#include "components/download/public/common/download_item.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/download_manager.h"
#include "third_party/skia/include/core/SkClipOp.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/compositor.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/gfx/geometry/outsets.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_operations.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "ui/gfx/text_elider.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/view.h"
#include "ui/views/view_tracker.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"

namespace rime {
namespace {

// Dia's magnet card (DownloadMagnetCard.xaml): 220×48, radius 8, a 24 DIP
// file icon, a 13 DIP title and an 11 DIP subtitle, 8 DIPs apart, 8×6 padding.
constexpr int kCardWidth = 220;
constexpr int kCardHeight = 48;
constexpr int kCardRadius = 8;
constexpr int kCardPaddingX = 8;
constexpr int kCardIconSize = 24;
constexpr int kCardIconSpacing = 8;
constexpr int kTitleFontSize = 13;
constexpr int kSubtitleFontSize = 11;

// The card starts this far above the bottom of the page panel.
constexpr int kCardStartBottomMargin = 48;

// The card arrives about the size of the button's glyph.
constexpr float kCardEndWidth = 20.0f;

// The flight, then the landing bounce, which starts as the card arrives.
constexpr base::TimeDelta kFlightDuration = base::Milliseconds(500);
constexpr base::TimeDelta kBounceDuration = base::Milliseconds(700);
constexpr base::TimeDelta kFadeInDuration = base::Milliseconds(60);
// The card fades out over the last part of the flight.
constexpr double kFadeOutStart = 0.6;

// Rime's teal accent, on a light and a dark toolbar.
constexpr SkColor kTealLight = SkColorSetRGB(0x2A, 0x84, 0xA4);
constexpr SkColor kTealDark = SkColorSetRGB(0x5C, 0xB8, 0xD6);

// Dia's landing keyframes (DownloadsButton.xaml), in seconds.
struct Keyframe {
  double time;
  double value;
};
constexpr std::array<Keyframe, 7> kBounceTranslateY = {{{0, -1},
                                                        {0.065, -4},
                                                        {0.145, -2.7},
                                                        {0.225, -0.25},
                                                        {0.32, 0.9},
                                                        {0.55, -0.2},
                                                        {0.70, 0}}};
constexpr std::array<Keyframe, 5> kBounceScaleX = {
    {{0, 1.15}, {0.075, 0.88}, {0.225, 1}, {0.30, 1.10}, {0.40, 1}}};
constexpr std::array<Keyframe, 5> kBounceScaleY = {
    {{0, 0.85}, {0.075, 1.20}, {0.225, 1}, {0.30, 0.90}, {0.40, 1}}};
// The accent copy of the glyph that flashes as the card lands.
constexpr std::array<Keyframe, 5> kHighlightOpacity = {
    {{0, 0}, {0.05, 0.37}, {0.2, 0.70}, {0.4, 0.41}, {0.7, 0}}};

template <size_t N>
double Sample(const std::array<Keyframe, N>& frames, double time) {
  if (time <= frames.front().time) {
    return frames.front().value;
  }
  for (size_t i = 1; i < N; ++i) {
    if (time <= frames[i].time) {
      const Keyframe& from = frames[i - 1];
      const Keyframe& to = frames[i];
      const double f = (time - from.time) / (to.time - from.time);
      return from.value + (to.value - from.value) * f;
    }
  }
  return frames.back().value;
}

// Whether the toolbar is dark: its icons are light. (The toolbar's own color
// can be see-through over the window's material.)
bool IsDarkToolbar(const views::View& view) {
  const ui::ColorProvider* provider = view.GetColorProvider();
  return provider &&
         !color_utils::IsDark(provider->GetColor(kColorToolbarButtonIcon));
}

SkColor GetTeal(const views::View& view) {
  return IsDarkToolbar(view) ? kTealDark : kTealLight;
}

// The card's look: a solid floating surface, as Dia's card is, in the colors
// of Rime's floating address bar with a faint outline.
struct CardColors {
  SkColor fill;
  SkColor outline;
  SkColor title;
  SkColor subtitle;
};

CardColors GetCardColors(bool dark) {
  if (dark) {
    return {SkColorSetRGB(0x26, 0x26, 0x26), SkColorSetA(SK_ColorWHITE, 0x14),
            SkColorSetA(SK_ColorWHITE, 0xE6), SkColorSetA(SK_ColorWHITE, 0x99)};
  }
  return {SkColorSetRGB(0xF9, 0xF9, 0xF9), SkColorSetA(SK_ColorBLACK, 0x12),
          SkColorSetA(SK_ColorBLACK, 0xE4), SkColorSetA(SK_ColorBLACK, 0x9E)};
}

gfx::ShadowValues GetCardShadows() {
  return {
      gfx::ShadowValue(gfx::Vector2d(0, 8), 24,
                       SkColorSetA(SK_ColorBLACK, 0x40)),
      gfx::ShadowValue(gfx::Vector2d(0, 1), 4,
                       SkColorSetA(SK_ColorBLACK, 0x33)),
  };
}

gfx::FontList GetFont(int size) {
  const gfx::FontList& base = ui::ResourceBundle::GetSharedInstance().GetFontList(
      ui::ResourceBundle::BaseFont);
  return base.DeriveWithSizeDelta(size - base.GetFontSize());
}

// What the card shows about the download.
struct CardContent {
  base::FilePath file_name;
  base::FilePath target_path;
  std::u16string subtitle;
};

// The download that just started: the newest one in the window's profile.
CardContent GetNewestDownload(Profile* profile) {
  CardContent content;
  content::DownloadManager* manager =
      profile ? profile->GetDownloadManager() : nullptr;
  if (!manager) {
    return content;
  }
  content::DownloadManager::DownloadVector items;
  manager->GetAllDownloads(&items);
  download::DownloadItem* newest = nullptr;
  for (download::DownloadItem* item : items) {
    if (item->IsTemporary()) {
      continue;
    }
    if (!newest || item->GetStartTime() > newest->GetStartTime()) {
      newest = item;
    }
  }
  if (!newest) {
    return content;
  }
  content.file_name = newest->GetFileNameToReportUser();
  content.target_path = newest->GetTargetFilePath();
  const GURL& url = newest->GetURL();
  if (url.SchemeIsHTTPOrHTTPS() && !url.host().empty()) {
    content.subtitle = base::UTF8ToUTF16(url.host());
  }
  return content;
}

// The downloads button, if it's showing; otherwise the toolbar's overflow
// button when the downloads button has overflowed into it.
views::View* FindTarget(BrowserView* browser_view) {
  views::View* found = nullptr;
  std::vector<views::View*> stack = {browser_view};
  while (!stack.empty() && !found) {
    views::View* view = stack.back();
    stack.pop_back();
    if (auto* container =
            views::AsViewClass<PinnedToolbarActionsContainer>(view)) {
      views::View* button = container->GetButtonFor(kActionShowDownloads);
      if (button && button->IsDrawn()) {
        found = button;
      }
      continue;
    }
    for (views::View* child : view->children()) {
      stack.push_back(child);
    }
  }
  if (found) {
    return found;
  }
  ToolbarView* toolbar = browser_view->toolbar();
  views::View* overflow = toolbar ? toolbar->overflow_button() : nullptr;
  return overflow && overflow->IsDrawn() ? overflow : nullptr;
}

// The view that shows a toolbar button's icon: a LabelButton's image is an
// ImageView child (its image container is protected).
views::View* GetButtonImageView(views::View* target) {
  if (!views::IsViewClass<views::LabelButton>(target)) {
    return nullptr;
  }
  for (views::View* child : target->children()) {
    if (views::IsViewClass<views::ImageView>(child)) {
      return child;
    }
  }
  return nullptr;
}

// The point the card flies to, and the glyph bounces around: the center of
// the button's icon.
gfx::PointF GetGlyphCenter(views::View* target) {
  if (views::View* image = GetButtonImageView(target)) {
    return gfx::PointF(image->bounds().CenterPoint());
  }
  return gfx::PointF(target->GetLocalBounds().CenterPoint());
}

// A transform that scales by (sx, sy) about `pivot` and then moves by
// `offset`.
gfx::Transform ScaleAbout(const gfx::PointF& pivot,
                          float sx,
                          float sy,
                          const gfx::Vector2dF& offset) {
  gfx::Transform transform;
  transform.Translate(pivot.OffsetFromOrigin() + offset);
  transform.Scale(sx, sy);
  transform.Translate(-pivot.OffsetFromOrigin());
  return transform;
}

// The teal copy of the button's glyph, laid over it while it lands.
class LandingHighlight : public views::View {
  METADATA_HEADER(LandingHighlight, views::View)

 public:
  explicit LandingHighlight(gfx::ImageSkia glyph) : glyph_(std::move(glyph)) {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    layer()->SetOpacity(0);
    SetCanProcessEventsWithinSubtree(false);
    GetViewAccessibility().SetIsIgnored(true);
  }
  LandingHighlight(const LandingHighlight&) = delete;
  LandingHighlight& operator=(const LandingHighlight&) = delete;
  ~LandingHighlight() override = default;

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override {
    if (glyph_.isNull()) {
      return;
    }
    const gfx::ImageSkia mask =
        gfx::ImageSkiaOperations::CreateColorMask(glyph_, GetTeal(*this));
    canvas->DrawImageInt(mask, (width() - mask.width()) / 2,
                         (height() - mask.height()) / 2);
  }

 private:
  const gfx::ImageSkia glyph_;
};

BEGIN_METADATA(LandingHighlight)
END_METADATA

// The flying card. It sits on its own layer at the top of the browser view,
// with room around the card for its shadow, and removes itself once the
// button has landed.
class DownloadFlightView : public views::View, public gfx::AnimationDelegate {
  METADATA_HEADER(DownloadFlightView, views::View)

 public:
  DownloadFlightView(views::View* target,
                     const gfx::PointF& start_center,
                     CardContent content)
      : start_center_(start_center), content_(std::move(content)) {
    target_.SetView(target);
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    layer()->SetOpacity(0);
    SetCanProcessEventsWithinSubtree(false);
    GetViewAccessibility().SetIsIgnored(true);

    gfx::Rect rect(gfx::ToRoundedPoint(start_center), gfx::Size());
    rect.Outset(gfx::Outsets::VH(kCardHeight / 2, kCardWidth / 2));
    rect.Inset(gfx::ShadowValue::GetMargin(GetCardShadows()));
    SetBoundsRect(rect);
  }
  DownloadFlightView(const DownloadFlightView&) = delete;
  DownloadFlightView& operator=(const DownloadFlightView&) = delete;
  ~DownloadFlightView() override { ResetTarget(); }

  void Start() {
    animation_.SetDuration(kFlightDuration + kBounceDuration);
    animation_.Start();
  }

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override {
    const CardColors colors = GetCardColors(IsDarkToolbar(*this));
    const gfx::Rect card = GetCardBounds();

    // The shadow, outside the card only.
    {
      gfx::ScopedCanvas scoped(canvas);
      canvas->sk_canvas()->clipRRect(
          SkRRect::MakeRectXY(gfx::RectToSkRect(card), kCardRadius,
                              kCardRadius),
          SkClipOp::kDifference, true);
      cc::PaintFlags shadow;
      shadow.setAntiAlias(true);
      shadow.setColor(colors.fill);
      shadow.setLooper(gfx::CreateShadowDrawLooper(GetCardShadows()));
      canvas->DrawRoundRect(card, kCardRadius, shadow);
    }

    cc::PaintFlags fill;
    fill.setAntiAlias(true);
    fill.setColor(colors.fill);
    canvas->DrawRoundRect(card, kCardRadius, fill);

    gfx::RectF outline(card);
    outline.Inset(0.5f);
    cc::PaintFlags stroke;
    stroke.setAntiAlias(true);
    stroke.setStyle(cc::PaintFlags::kStroke_Style);
    stroke.setStrokeWidth(1);
    stroke.setColor(colors.outline);
    canvas->DrawRoundRect(outline, kCardRadius - 0.5f, stroke);

    // The file's icon, or the downloads glyph in teal until Windows has
    // given one.
    const gfx::Rect icon(card.x() + kCardPaddingX,
                         card.y() + (card.height() - kCardIconSize) / 2,
                         kCardIconSize, kCardIconSize);
    const gfx::ImageSkia file_icon = GetFileIcon();
    if (!file_icon.isNull()) {
      canvas->DrawImageInt(file_icon, 0, 0, file_icon.width(),
                           file_icon.height(), icon.x(), icon.y(),
                           icon.width(), icon.height(), true);
    } else {
      const gfx::ImageSkia glyph =
          gfx::CreateVectorIcon(kDownloadIcon, 20, GetTeal(*this));
      canvas->DrawImageInt(glyph, icon.x() + (icon.width() - glyph.width()) / 2,
                           icon.y() + (icon.height() - glyph.height()) / 2);
    }

    // The name keeps its extension when it's cut short, as in Dia.
    const int text_x = icon.right() + kCardIconSpacing;
    const int text_width = card.right() - kCardPaddingX - text_x;
    const gfx::FontList title_font = GetFont(kTitleFontSize);
    const gfx::FontList subtitle_font = GetFont(kSubtitleFontSize);
    const std::u16string title =
        content_.file_name.empty()
            ? u"Download started"
            : gfx::ElideFilename(content_.file_name, title_font, text_width);
    const std::u16string subtitle =
        content_.subtitle.empty()
            ? u"Downloading"
            : gfx::ElideText(content_.subtitle, subtitle_font, text_width,
                             gfx::ELIDE_TAIL);
    const int title_height = title_font.GetHeight();
    const int subtitle_height = subtitle_font.GetHeight();
    const int text_y =
        card.y() + (card.height() - title_height - subtitle_height) / 2;
    canvas->DrawStringRect(title, title_font, colors.title,
                           gfx::Rect(text_x, text_y, text_width, title_height));
    canvas->DrawStringRect(
        subtitle, subtitle_font, colors.subtitle,
        gfx::Rect(text_x, text_y + title_height, text_width, subtitle_height));
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    const base::TimeDelta elapsed =
        (kFlightDuration + kBounceDuration) * animation->GetCurrentValue();
    UpdateFlight(std::min(1.0, elapsed / kFlightDuration), elapsed);
    if (elapsed >= kFlightDuration) {
      UpdateBounce((elapsed - kFlightDuration).InSecondsF());
    }
  }

  void AnimationEnded(const gfx::Animation* animation) override {
    ResetTarget();
    layer()->SetOpacity(0);
    // Not from inside the animation's own callback.
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&DownloadFlightView::RemoveSelf,
                                  weak_factory_.GetWeakPtr()));
  }

  void AnimationCanceled(const gfx::Animation* animation) override {
    AnimationEnded(animation);
  }

 private:
  gfx::Rect GetCardBounds() const {
    gfx::Rect card = GetLocalBounds();
    card.Inset(-gfx::ShadowValue::GetMargin(GetCardShadows()));
    return card;
  }

  // The icon Windows has for the file's type, once the download bubble has
  // looked it up.
  gfx::ImageSkia GetFileIcon() const {
    if (content_.target_path.empty() || !g_browser_process ||
        !g_browser_process->icon_manager()) {
      return gfx::ImageSkia();
    }
    const views::Widget* widget = GetWidget();
    const float scale =
        widget && widget->GetCompositor()
            ? widget->GetCompositor()->device_scale_factor()
            : 1.0f;
    gfx::Image* image = g_browser_process->icon_manager()->LookupIconFromFilepath(
        content_.target_path, IconLoader::NORMAL, scale);
    return image ? *image->ToImageSkia() : gfx::ImageSkia();
  }

  // Moves the card along its curve: up from the page, then over to the
  // button, shrinking and fading as it arrives.
  void UpdateFlight(double t, base::TimeDelta elapsed) {
    gfx::PointF end = end_center_;
    if (views::View* target = target_.view(); target && parent()) {
      end = views::View::ConvertRectToTarget(
                target, parent(), gfx::RectF(GetGlyphCenter(target), gfx::SizeF()))
                .origin();
      end_center_ = end;
    }
    const double e = gfx::Tween::CalculateValue(gfx::Tween::EASE_IN_OUT, t);
    // A quadratic curve whose control point sits above the start, so the card
    // rises first and then sweeps toward the button.
    const gfx::PointF& p0 = start_center_;
    const gfx::PointF control(p0.x(), end.y() + (p0.y() - end.y()) * 0.3f);
    const float u = 1.0f - e;
    const gfx::PointF position(
        u * u * p0.x() + 2 * u * e * control.x() + e * e * end.x(),
        u * u * p0.y() + 2 * u * e * control.y() + e * e * end.y());
    const float end_scale = kCardEndWidth / kCardWidth;
    const float scale = 1.0f + (end_scale - 1.0f) * static_cast<float>(e * e);

    const gfx::PointF local_center(GetCardBounds().CenterPoint());
    const gfx::PointF origin_center =
        local_center + bounds().OffsetFromOrigin();
    layer()->SetTransform(
        ScaleAbout(local_center, scale, scale, position - origin_center));

    const double fade_in = std::min(1.0, elapsed / kFadeInDuration);
    const double fade_out =
        std::clamp((t - kFadeOutStart) / (1.0 - kFadeOutStart), 0.0, 1.0);
    layer()->SetOpacity(static_cast<float>(
        fade_in * (1.0 - gfx::Tween::CalculateValue(gfx::Tween::EASE_IN,
                                                    fade_out))));
  }

  // Squash and stretch on the button, with Dia's keyframes.
  void UpdateBounce(double seconds) {
    views::View* target = target_.view();
    if (!target || !target->layer()) {
      return;
    }
    if (!bouncing_) {
      bouncing_ = true;
      original_transform_ = target->layer()->transform();
      if (auto* button = views::AsViewClass<views::LabelButton>(target)) {
        views::View* image = GetButtonImageView(target);
        gfx::ImageSkia glyph = button->GetImage(button->GetState());
        if (image && !glyph.isNull()) {
          auto* highlight = target->AddChildView(
              std::make_unique<LandingHighlight>(std::move(glyph)));
          highlight->SetBoundsRect(image->bounds());
          highlight_.SetView(highlight);
        }
      }
    }
    const gfx::Transform bounce = ScaleAbout(
        GetGlyphCenter(target), Sample(kBounceScaleX, seconds),
        Sample(kBounceScaleY, seconds),
        gfx::Vector2dF(0, Sample(kBounceTranslateY, seconds)));
    gfx::Transform transform = original_transform_;
    transform.PreConcat(bounce);
    target->layer()->SetTransform(transform);
    if (views::View* highlight = highlight_.view()) {
      highlight->layer()->SetOpacity(
          static_cast<float>(Sample(kHighlightOpacity, seconds)));
    }
  }

  // Puts the button back as it was.
  void ResetTarget() {
    views::View* target = target_.view();
    if (bouncing_ && target && target->layer()) {
      target->layer()->SetTransform(original_transform_);
    }
    bouncing_ = false;
    if (views::View* highlight = highlight_.view()) {
      highlight_.SetView(nullptr);
      if (highlight->parent()) {
        highlight->parent()->RemoveChildViewT(highlight);
      }
    }
  }

  void RemoveSelf() {
    if (parent()) {
      parent()->RemoveChildViewT(this);
    }
  }

  const gfx::PointF start_center_;
  gfx::PointF end_center_;
  const CardContent content_;
  views::ViewTracker target_;
  views::ViewTracker highlight_;
  bool bouncing_ = false;
  gfx::Transform original_transform_;
  gfx::LinearAnimation animation_{this};
  base::WeakPtrFactory<DownloadFlightView> weak_factory_{this};
};

BEGIN_METADATA(DownloadFlightView)
END_METADATA

}  // namespace

bool MaybeShowDownloadFlight(BrowserView* browser_view) {
  if (!browser_view || !gfx::Animation::ShouldRenderRichAnimation()) {
    return false;
  }
  Profile* const profile = browser_view->GetProfile();
  if (!profile ||
      !profile->GetPrefs()->GetBoolean(prefs::kDownloadAnimation)) {
    return false;
  }

  // One flight at a time per window, so two don't bounce the button at once.
  for (views::View* child : browser_view->children()) {
    if (views::IsViewClass<DownloadFlightView>(child)) {
      return true;
    }
  }

  views::View* const target = FindTarget(browser_view);
  views::View* const page = browser_view->contents_container();
  if (!target || !page || !page->IsDrawn()) {
    return true;
  }
  const gfx::Rect page_bounds = views::View::ConvertRectToTarget(
      page, browser_view, page->GetLocalBounds());
  if (page_bounds.width() < kCardWidth ||
      page_bounds.height() < kCardHeight * 3) {
    return true;
  }
  const gfx::PointF start(
      page_bounds.CenterPoint().x(),
      page_bounds.bottom() - kCardStartBottomMargin - kCardHeight / 2.0f);

  auto* flight = browser_view->AddChildView(std::make_unique<DownloadFlightView>(
      target, start, GetNewestDownload(profile)));
  flight->Start();
  return true;
}

}  // namespace rime
