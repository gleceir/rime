// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/rime_toast.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/browser_element_identifiers.h"
#include "chrome/browser/ui/views/interaction/browser_elements_views.h"
#include "chrome/browser/ui/views/rime/rime_design.h"
#include "components/prefs/pref_service.h"
#include "third_party/skia/include/core/SkClipOp.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "third_party/skia/include/core/SkTileMode.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/events/event.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/font.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "ui/gfx/text_constants.h"
#include "ui/gfx/text_utils.h"
#include "ui/gfx/vector_icon_types.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/label.h"
#include "ui/views/view.h"
#include "ui/views/view_observer.h"
#include "ui/views/view_targeter.h"
#include "ui/views/view_targeter_delegate.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace rime {

ToastSpec::ToastSpec() = default;
ToastSpec::ToastSpec(ToastSpec&&) = default;
ToastSpec& ToastSpec::operator=(ToastSpec&&) = default;
ToastSpec::~ToastSpec() = default;

namespace {

// The pill, after Dia's toast shell (DiaToastsV2/ToastShellView.xaml): a
// 16 DIP glyph in a 20 DIP slot, 8 DIPs from 13 DIP text, and an optional
// button with 12 DIP corners. Rime's pill is fully round.
constexpr int kPillHeight = 36;
constexpr float kPillRadius = kPillHeight / 2.0f;
constexpr int kIconSlot = 20;
constexpr int kIconSize = 16;
constexpr int kLeadingPadding = 10;
constexpr int kIconTextGap = 8;
constexpr int kTrailingPadding = 16;
constexpr int kFontSize = kTextBody;
constexpr int kButtonGap = 12;
// The button's corners are concentric with the pill's.
constexpr int kButtonHeight = 24;
constexpr int kButtonEndPadding = (kPillHeight - kButtonHeight) / 2;
constexpr int kButtonRadius = kButtonHeight / 2;
constexpr int kButtonHorizontalPadding = 8;

// Where the pill floats: centered over the page, this far above its bottom,
// and never closer than this to its sides.
constexpr int kBottomMargin = 24;
constexpr int kSideMargin = 16;

// The page behind the pill is blurred, as behind the floating address bar.
constexpr float kBlurSigma = 24.0f;

// Timings. The pill fades in and rises as Dia's popovers do, and leaves a
// little faster than it came.
constexpr base::TimeDelta kShowDuration = kMotionToastIn;
constexpr base::TimeDelta kHideDuration = kMotionFadeOut;
constexpr int kRiseDistance = kPopoverRise;
constexpr base::TimeDelta kIconDuration = kMotionPop;
constexpr base::TimeDelta kDwell = base::Seconds(3);
constexpr base::TimeDelta kDwellWithAction = base::Seconds(5);
// How long the pill stays after the pointer leaves it.
constexpr base::TimeDelta kDwellAfterHover = base::Seconds(2);

// Rime's teal accent, as on the floating address bar's URLs.
constexpr SkColor kAccentLight = SkColorSetRGB(0x2A, 0x84, 0xA4);
constexpr SkColor kAccentDark = SkColorSetRGB(0x5C, 0xB8, 0xD6);

bool IsDarkSurface(const views::View* view) {
  const ui::ColorProvider* const provider = view->GetColorProvider();
  return provider &&
         color_utils::IsDark(provider->GetColor(ui::kColorPrimaryBackground));
}

// The pill's material: Rime's acrylic tint over the blurred page, as the
// floating address bar's box has, then Dia's highlights: a faint white wash
// from the top and a lit rim along the top half.
struct PillColors {
  SkColor fill;
  SkColor surface_highlight;
  SkColor outline;
  SkColor rim;
};

PillColors GetPillColors(bool dark) {
  if (dark) {
    return {GetFloatingFill(dark), SkColorSetA(SK_ColorWHITE, 0x0F),
            GetFloatingOutline(dark), SkColorSetA(SK_ColorWHITE, 0x38)};
  }
  return {GetFloatingFill(dark), SkColorSetA(SK_ColorWHITE, 0x1F),
          GetFloatingOutline(dark), SkColorSetA(SK_ColorWHITE, 0xAC)};
}

gfx::ShadowValues GetPillShadows() {
  return GetShadows(Elevation::kToast);
}

class ToastView;

// The icon, which pops in as the pill arrives.
class ToastIcon : public views::View, public gfx::AnimationDelegate {
  METADATA_HEADER(ToastIcon, views::View)

 public:
  explicit ToastIcon(const gfx::VectorIcon& icon) : icon_(icon) {
    SetCanProcessEventsWithinSubtree(false);
    animation_.SetDuration(kIconDuration);
  }
  ToastIcon(const ToastIcon&) = delete;
  ToastIcon& operator=(const ToastIcon&) = delete;
  ~ToastIcon() override = default;

  void Start() {
    if (Animates()) {
      animation_.Start();
    }
  }

  void SetIcon(const gfx::VectorIcon& icon) {
    if (&icon == &*icon_) {
      return;
    }
    icon_ = raw_ref(icon);
    SchedulePaint();
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(kIconSlot, kIconSlot);
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const double t = animation_.is_animating() ? animation_.GetCurrentValue()
                                               : 1.0;
    const float scale = animation_.is_animating() ? PopScale(t) : 1.0f;
    if (scale <= 0.0f) {
      return;
    }
    SkColor color = GetColorProvider()->GetColor(ui::kColorPrimaryForeground);
    const double alpha = std::min(1.0, t / 0.3);
    color = SkColorSetA(color,
                        static_cast<U8CPU>(SkColorGetA(color) * alpha + 0.5));
    gfx::ScopedCanvas scoped(canvas);
    // At rest the icon sits on whole pixels, so its strokes stay crisp.
    const int offset = (kIconSlot - kIconSize) / 2;
    canvas->Translate(gfx::Vector2d(offset, offset));
    if (scale != 1.0f) {
      const float center = kIconSize / 2.0f;
      canvas->sk_canvas()->translate(center, center);
      canvas->sk_canvas()->scale(scale, scale);
      canvas->sk_canvas()->translate(-center, -center);
    }
    gfx::PaintVectorIcon(canvas, *icon_, kIconSize, color);
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    SchedulePaint();
  }
  void AnimationEnded(const gfx::Animation* animation) override {
    SchedulePaint();
  }

 private:
  raw_ref<const gfx::VectorIcon> icon_;
  gfx::LinearAnimation animation_{this};
};

BEGIN_METADATA(ToastIcon)
END_METADATA

// The action button: teal text, with a faint teal wash under the pointer.
class ToastActionButton : public views::Button {
  METADATA_HEADER(ToastActionButton, views::Button)

 public:
  ToastActionButton(PressedCallback callback, const std::u16string& text)
      : views::Button(std::move(callback)) {
    label_ = AddChildView(std::make_unique<views::Label>(text));
    label_->SetAutoColorReadabilityEnabled(false);
    label_->SetSubpixelRenderingEnabled(false);
    label_->SetCanProcessEventsWithinSubtree(false);
    const gfx::FontList& font = label_->font_list();
    label_->SetFontList(
        WithTextSize(font, kFontSize, gfx::Font::Weight::SEMIBOLD));
    GetViewAccessibility().SetName(text);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  kButtonRadius);
  }
  ToastActionButton(const ToastActionButton&) = delete;
  ToastActionButton& operator=(const ToastActionButton&) = delete;
  ~ToastActionButton() override = default;

  // views::Button:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    const gfx::Size text = label_->GetPreferredSize();
    return gfx::Size(text.width() + 2 * kButtonHorizontalPadding,
                     kButtonHeight);
  }

  void Layout(PassKey) override { label_->SetBoundsRect(GetLocalBounds()); }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    label_->SetEnabledColor(Accent());
  }

  void OnPaintBackground(gfx::Canvas* canvas) override {
    const ButtonState state = GetState();
    if (state != STATE_HOVERED && state != STATE_PRESSED) {
      return;
    }
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(SkColorSetA(Accent(), state == STATE_PRESSED ? 0x33 : 0x1F));
    canvas->DrawRoundRect(gfx::RectF(GetLocalBounds()), kButtonRadius, flags);
  }

 protected:
  void StateChanged(ButtonState old_state) override { SchedulePaint(); }

 private:
  SkColor Accent() const {
    return IsDarkSurface(this) ? kAccentDark : kAccentLight;
  }

  raw_ptr<views::Label> label_ = nullptr;
};

BEGIN_METADATA(ToastActionButton)
END_METADATA

// An odometer toast's text. When it changes, each digit of its number that
// differs rolls to its new value: up when the number grows, down when it
// shrinks, the rightmost digit first and each one to its left a little after.
// The text is aligned to the right, so the number stays put against what
// follows it (the "%" of a zoom level), and a digit the number loses rolls
// away at its left.
class OdometerText : public views::View, public gfx::AnimationDelegate {
  METADATA_HEADER(OdometerText, views::View)

 public:
  OdometerText(const std::u16string& text, const gfx::FontList& font_list)
      : text_(text), font_list_(font_list) {
    SetCanProcessEventsWithinSubtree(false);
  }
  OdometerText(const OdometerText&) = delete;
  OdometerText& operator=(const OdometerText&) = delete;
  ~OdometerText() override = default;

  void SetText(const std::u16string& text) {
    if (text == text_) {
      return;
    }
    old_text_ = text_;
    text_ = text;
    rolls_up_ = Number(text_) >= Number(old_text_);
    if (Animates()) {
      roll_duration_ = kRollDuration + kRollStagger * (DigitCount() - 1);
      animation_.SetDuration(roll_duration_);
      animation_.Start();
    } else {
      old_text_.clear();
    }
    PreferredSizeChanged();
    SchedulePaint();
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    int width = gfx::GetStringWidth(text_, font_list_);
    if (animation_.is_animating()) {
      width = std::max(width, gfx::GetStringWidth(old_text_, font_list_));
    }
    return gfx::Size(width, font_list_.GetHeight());
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const SkColor color =
        GetColorProvider()->GetColor(ui::kColorPrimaryForeground);
    const int line_height = font_list_.GetHeight();
    const gfx::Rect line(0, (height() - line_height) / 2, width(),
                         line_height);
    if (!animation_.is_animating()) {
      DrawText(canvas, text_, width(), line, color);
      return;
    }

    gfx::ScopedCanvas scoped(canvas);
    canvas->ClipRect(line);
    // The two texts laid out from the right edge, one character at a time.
    const GlyphRun old_layout = LayOut(old_text_);
    const GlyphRun new_layout = LayOut(text_);
    const size_t count = std::max(old_layout.size(), new_layout.size());
    const base::TimeDelta elapsed =
        animation_.GetCurrentValue() * roll_duration_;
    size_t digit = 0;
    for (size_t k = 0; k < count; ++k) {
      const Glyph* old_glyph = k < old_layout.size() ? &old_layout[k] : nullptr;
      const Glyph* new_glyph = k < new_layout.size() ? &new_layout[k] : nullptr;
      if (old_glyph && new_glyph && old_glyph->c == new_glyph->c) {
        DrawGlyph(canvas, *new_glyph, line, 0, color);
        if (IsDigit(new_glyph->c)) {
          ++digit;
        }
        continue;
      }
      // This digit starts rolling after the ones to its right.
      const double t = gfx::Tween::CalculateValue(
          gfx::Tween::EASE_OUT,
          std::clamp((elapsed - kRollStagger * digit) / kRollDuration, 0.0,
                     1.0));
      ++digit;
      const int direction = rolls_up_ ? -1 : 1;
      if (old_glyph) {
        DrawGlyph(canvas, *old_glyph, line,
                  static_cast<int>(direction * t * line_height),
                  FadeTo(color, 1.0 - t));
      }
      if (new_glyph) {
        DrawGlyph(canvas, *new_glyph, line,
                  static_cast<int>(-direction * (1.0 - t) * line_height),
                  FadeTo(color, t));
      }
    }
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    SchedulePaint();
  }
  void AnimationEnded(const gfx::Animation* animation) override {
    old_text_.clear();
    // The width the old text needed is given back.
    PreferredSizeChanged();
    SchedulePaint();
  }

 private:
  static constexpr base::TimeDelta kRollDuration = base::Milliseconds(220);
  static constexpr base::TimeDelta kRollStagger = base::Milliseconds(40);

  struct Glyph {
    char16_t c;
    int x;
  };
  // Characters from the last to the first, each with its left edge.
  using GlyphRun = std::vector<Glyph>;

  static bool IsDigit(char16_t c) { return c >= u'0' && c <= u'9'; }

  static SkColor FadeTo(SkColor color, double opacity) {
    return SkColorSetA(color, static_cast<U8CPU>(SkColorGetA(color) * opacity +
                                                 0.5));
  }

  // The number in `text`, from its digits, for which way to roll.
  static int64_t Number(const std::u16string& text) {
    int64_t value = 0;
    for (char16_t c : text) {
      if (IsDigit(c)) {
        value = value * 10 + (c - u'0');
      }
    }
    return value;
  }

  size_t DigitCount() const {
    return std::max<size_t>(
        1, std::max(std::ranges::count_if(text_, IsDigit),
                    std::ranges::count_if(old_text_, IsDigit)));
  }

  GlyphRun LayOut(const std::u16string& text) const {
    GlyphRun layout;
    int right = width();
    for (size_t i = text.size(); i > 0; --i) {
      const std::u16string c(1, text[i - 1]);
      right -= gfx::GetStringWidth(c, font_list_);
      layout.push_back({text[i - 1], right});
    }
    return layout;
  }

  void DrawText(gfx::Canvas* canvas,
                const std::u16string& text,
                int right,
                const gfx::Rect& line,
                SkColor color) const {
    const int text_width = gfx::GetStringWidth(text, font_list_);
    canvas->DrawStringRect(
        text, font_list_, color,
        gfx::Rect(right - text_width, line.y(), text_width, line.height()));
  }

  void DrawGlyph(gfx::Canvas* canvas,
                 const Glyph& glyph,
                 const gfx::Rect& line,
                 int dy,
                 SkColor color) const {
    const std::u16string c(1, glyph.c);
    const int glyph_width = gfx::GetStringWidth(c, font_list_);
    canvas->DrawStringRect(
        c, font_list_, color,
        gfx::Rect(glyph.x, line.y() + dy, glyph_width, line.height()));
  }

  std::u16string text_;
  std::u16string old_text_;
  const gfx::FontList font_list_;
  bool rolls_up_ = true;
  base::TimeDelta roll_duration_;
  gfx::LinearAnimation animation_{this};
};

BEGIN_METADATA(OdometerText)
END_METADATA

// The pill itself: on a layer of its own, so the page behind it can be
// blurred and its corners clipped.
class ToastPill : public views::View {
  METADATA_HEADER(ToastPill, views::View)

 public:
  ToastPill(ToastView* toast, const ToastSpec& spec, bool has_action);
  ToastPill(const ToastPill&) = delete;
  ToastPill& operator=(const ToastPill&) = delete;
  ~ToastPill() override = default;

  void StartIcon() {
    if (icon_) {
      icon_->Start();
    }
  }

  // An odometer toast's update: rolls the number, and swaps the icon without
  // popping it in again.
  void UpdateOdometer(const ToastSpec& spec) {
    if (odometer_) {
      odometer_->SetText(spec.text);
    }
    if (icon_ && spec.icon) {
      icon_->SetIcon(*spec.icon);
    }
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    int width = kLeadingPadding;
    if (icon_) {
      width += kIconSlot + kIconTextGap;
    } else {
      width += kTrailingPadding - kLeadingPadding;
    }
    width += text_view()->GetPreferredSize().width();
    if (button_) {
      width += kButtonGap + button_->GetPreferredSize().width() +
               kButtonEndPadding;
    } else {
      width += kTrailingPadding;
    }
    return gfx::Size(width, kPillHeight);
  }

  void Layout(PassKey) override {
    const gfx::Rect bounds = GetLocalBounds();
    int x = icon_ ? kLeadingPadding : kTrailingPadding;
    if (icon_) {
      icon_->SetBounds(x, (bounds.height() - kIconSlot) / 2, kIconSlot,
                       kIconSlot);
      x += kIconSlot + kIconTextGap;
    }
    int end = bounds.width();
    if (button_) {
      const gfx::Size button_size = button_->GetPreferredSize();
      end -= kButtonEndPadding + button_size.width();
      button_->SetBounds(end, (bounds.height() - button_size.height()) / 2,
                         button_size.width(), button_size.height());
      end -= kButtonGap;
    } else {
      end -= kTrailingPadding;
    }
    text_view()->SetBounds(x, 0, std::max(0, end - x), bounds.height());
  }

  void ChildPreferredSizeChanged(views::View* child) override {
    // The odometer widens or narrows as its number changes.
    PreferredSizeChanged();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const PillColors colors = GetPillColors(IsDarkSurface(this));
    const gfx::RectF bounds(GetLocalBounds());
    canvas->DrawColor(colors.fill);

    cc::PaintFlags flags;
    flags.setAntiAlias(true);

    // A wash of white from the top, fading out downward.
    const SkPoint wash_points[] = {SkPoint::Make(0, 0),
                                   SkPoint::Make(0, bounds.height())};
    const SkColor4f wash_colors[] = {
        SkColor4f::FromColor(colors.surface_highlight),
        SkColor4f::FromColor(SkColorSetA(colors.surface_highlight, 0))};
    flags.setShader(cc::PaintShader::MakeLinearGradient(
        wash_points, wash_colors, nullptr, 2, SkTileMode::kClamp));
    canvas->DrawRoundRect(bounds, kPillRadius, flags);

    // A faint outline all round, so a pill over a page of its own color
    // keeps its shape.
    gfx::RectF edge = bounds;
    edge.Inset(0.5f);
    flags.setShader(nullptr);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1);
    flags.setColor(colors.outline);
    canvas->DrawRoundRect(edge, kPillRadius - 0.5f, flags);

    // The lit rim: bright along the top, gone by halfway down.
    const SkPoint rim_points[] = {SkPoint::Make(0, 0),
                                  SkPoint::Make(0, bounds.height() / 2)};
    const SkColor4f rim_colors[] = {
        SkColor4f::FromColor(colors.rim),
        SkColor4f::FromColor(SkColorSetA(colors.rim, 0))};
    flags.setShader(cc::PaintShader::MakeLinearGradient(
        rim_points, rim_colors, nullptr, 2, SkTileMode::kClamp));
    canvas->DrawRoundRect(edge, kPillRadius - 0.5f, flags);
  }

  void OnMouseEntered(const ui::MouseEvent& event) override;
  void OnMouseExited(const ui::MouseEvent& event) override;

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    SchedulePaint();
  }

 private:
  views::View* text_view() const {
    return odometer_ ? static_cast<views::View*>(odometer_.get())
                     : static_cast<views::View*>(label_.get());
  }

  const raw_ptr<ToastView> toast_;
  raw_ptr<ToastIcon> icon_ = nullptr;
  // The text: a label, or for an odometer toast, its rolling text.
  raw_ptr<views::Label> label_ = nullptr;
  raw_ptr<OdometerText> odometer_ = nullptr;
  raw_ptr<ToastActionButton> button_ = nullptr;
};

BEGIN_METADATA(ToastPill)
END_METADATA

// Holds the pill, with room around it for its shadow, at the top of the
// browser view. Owned by the browser view, so it goes with the window.
// It finds the browser view and the page panel by their element IDs, so this
// target doesn't need BrowserView's, which would make a cycle with the many
// targets that show toasts.
class ToastView : public views::View,
                  public views::ViewTargeterDelegate,
                  public views::ViewObserver,
                  public gfx::AnimationDelegate {
  METADATA_HEADER(ToastView, views::View)

 public:
  ToastView(views::View* browser_view, views::View* contents, ToastSpec spec)
      : browser_view_(browser_view), contents_(contents) {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    SetEventTargeter(std::make_unique<views::ViewTargeter>(this));

    odometer_ = spec.odometer;
    has_action_ = !odometer_ && !spec.action_label.empty() &&
                  !spec.action.is_null();
    text_ = spec.text;
    pill_ = AddChildView(std::make_unique<ToastPill>(this, spec, has_action_));
    if (has_action_) {
      action_ = std::move(spec.action);
    }

    slide_.SetTweenType(gfx::Tween::EASE_OUT);
    slide_.SetSlideDuration(kShowDuration);
  }
  ToastView(const ToastView&) = delete;
  ToastView& operator=(const ToastView&) = delete;
  ~ToastView() override = default;

  // Shows the pill once it is in the browser view.
  void Start() {
    if (contents_) {
      contents_observation_.Observe(contents_);
    }
    UpdateBounds();
    if (Animates()) {
      slide_.Reset(0);
      slide_.Show();
    } else {
      slide_.Reset(1);
    }
    ApplySlide();
    pill_->StartIcon();
    pill_->GetViewAccessibility().AnnouncePolitely(text_);
    StartTimer(has_action_ ? kDwellWithAction : kDwell);
  }

  // Whether `spec` updates this toast in place instead of replacing it.
  bool CanUpdate(const ToastSpec& spec) const {
    return odometer_ && spec.odometer && !closing_;
  }

  // Rolls the number to `spec`'s and keeps the pill up a while longer.
  void Update(const ToastSpec& spec) {
    text_ = spec.text;
    pill_->UpdateOdometer(spec);
    UpdateBounds();
    pill_->GetViewAccessibility().AnnouncePolitely(text_);
    if (!pill_->IsMouseHovered()) {
      StartTimer(kDwell);
    }
  }

  // Takes the pill away at once, as when another toast replaces it.
  void CloseNow() {
    if (closing_) {
      return;
    }
    closing_ = true;
    timer_.Stop();
    SetVisible(false);
    DeleteSoon();
  }

  // Fades the pill out, then removes it.
  void Dismiss() {
    if (closing_) {
      return;
    }
    closing_ = true;
    timer_.Stop();
    if (!Animates() || !slide_.GetCurrentValue()) {
      SetVisible(false);
      DeleteSoon();
      return;
    }
    slide_.SetTweenType(gfx::Tween::EASE_IN);
    slide_.SetSlideDuration(kHideDuration);
    slide_.Hide();
  }

  void RunAction() {
    if (closing_ || action_.is_null()) {
      return;
    }
    base::OnceClosure action = std::move(action_);
    Dismiss();
    // The toast is only removed later, so the action may show another.
    std::move(action).Run();
  }

  // The pointer over the pill keeps it showing.
  void OnPillHovered(bool hovered) {
    if (closing_) {
      return;
    }
    if (hovered) {
      timer_.Stop();
    } else {
      StartTimer(kDwellAfterHover);
    }
  }

  // views::View:
  void Layout(PassKey) override {
    gfx::Rect pill = GetLocalBounds();
    pill.Inset(-gfx::ShadowValue::GetMargin(GetPillShadows()));
    pill_->SetBoundsRect(pill);
  }

  void OnPaint(gfx::Canvas* canvas) override {
    // Only the shadow: the pill paints itself on its own layer.
    const gfx::Rect pill = pill_->bounds();
    gfx::ScopedCanvas scoped(canvas);
    canvas->sk_canvas()->clipRRect(
        SkRRect::MakeRectXY(gfx::RectToSkRect(pill), kPillRadius,
                            kPillRadius),
        SkClipOp::kDifference, /*do_anti_alias=*/true);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(SK_ColorBLACK);
    flags.setLooper(gfx::CreateShadowDrawLooper(GetPillShadows()));
    canvas->DrawRoundRect(gfx::RectF(pill), kPillRadius, flags);
  }

  void ChildPreferredSizeChanged(views::View* child) override {
    // An odometer's pill narrows once its old number has rolled away.
    UpdateBounds();
  }

  // views::ViewTargeterDelegate:
  bool DoesIntersectRect(const views::View* target,
                         const gfx::Rect& rect) const override {
    // Only the pill takes the pointer, not the room for its shadow.
    return !closing_ && pill_->bounds().Intersects(rect);
  }

  // views::ViewObserver:
  void OnViewBoundsChanged(views::View* observed_view) override {
    UpdateBounds();
  }
  void OnViewIsDeleting(views::View* observed_view) override {
    contents_observation_.Reset();
    contents_ = nullptr;
  }

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override {
    ApplySlide();
  }
  void AnimationEnded(const gfx::Animation* animation) override {
    ApplySlide();
    if (closing_) {
      SetVisible(false);
      DeleteSoon();
    }
  }

 private:
  void StartTimer(base::TimeDelta delay) {
    timer_.Start(FROM_HERE, delay,
                 base::BindOnce(&ToastView::Dismiss, base::Unretained(this)));
  }

  void ApplySlide() {
    const double value = slide_.GetCurrentValue();
    layer()->SetOpacity(static_cast<float>(value));
    gfx::Transform transform;
    // Rises into place, and sinks a little as it leaves.
    transform.Translate(
        0.0f, static_cast<float>((1.0 - value) *
                                 (closing_ ? kRiseDistance / 2 : kRiseDistance)));
    layer()->SetTransform(transform);
  }

  // Centers the pill near the bottom of the page.
  void UpdateBounds() {
    gfx::Rect area = browser_view_->GetLocalBounds();
    if (contents_ && contents_->parent() && contents_->GetVisible()) {
      area = views::View::ConvertRectToTarget(
          contents_->parent(), browser_view_.get(), contents_->bounds());
    }
    const int max_width = std::max(0, area.width() - 2 * kSideMargin);
    const int width = std::min(pill_->GetPreferredSize().width(), max_width);
    gfx::Rect pill(area.x() + (area.width() - width) / 2,
                   area.bottom() - kBottomMargin - kPillHeight, width,
                   kPillHeight);
    pill.Inset(gfx::ShadowValue::GetMargin(GetPillShadows()));
    SetBoundsRect(pill);
  }

  void DeleteSoon() {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&ToastView::DeleteNow, weak_factory_.GetWeakPtr()));
  }

  void DeleteNow() {
    if (parent()) {
      // Destroys this.
      parent()->RemoveChildViewT(this);
    }
  }

  const raw_ptr<views::View> browser_view_;
  // The page panel: the pages, without the toolbar.
  raw_ptr<views::View> contents_;
  raw_ptr<ToastPill> pill_ = nullptr;
  std::u16string text_;
  bool odometer_ = false;
  bool has_action_ = false;
  base::OnceClosure action_;
  bool closing_ = false;
  gfx::SlideAnimation slide_{this};
  base::OneShotTimer timer_;
  base::ScopedObservation<views::View, views::ViewObserver>
      contents_observation_{this};
  base::WeakPtrFactory<ToastView> weak_factory_{this};
};

BEGIN_METADATA(ToastView)
END_METADATA

ToastPill::ToastPill(ToastView* toast, const ToastSpec& spec, bool has_action)
    : toast_(toast) {
  SetPaintToLayer();
  layer()->SetFillsBoundsOpaquely(false);
  layer()->SetBackgroundBlur(kBlurSigma);
  layer()->SetRoundedCornerRadius(gfx::RoundedCornersF(kPillRadius));
  layer()->SetIsFastRoundedCorner(true);
  SetNotifyEnterExitOnChild(true);

  if (spec.icon) {
    icon_ = AddChildView(std::make_unique<ToastIcon>(*spec.icon));
  }
  if (spec.odometer) {
    odometer_ = AddChildView(std::make_unique<OdometerText>(
        spec.text,
        WithTextSize(views::Label::GetDefaultFontList(), kFontSize)));
  } else {
    label_ = AddChildView(std::make_unique<views::Label>(spec.text));
    label_->SetAutoColorReadabilityEnabled(false);
    // The pill's layer isn't opaque.
    label_->SetSubpixelRenderingEnabled(false);
    label_->SetElideBehavior(gfx::ELIDE_TAIL);
    label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    label_->SetEnabledColor(ui::kColorPrimaryForeground);
    label_->SetCanProcessEventsWithinSubtree(false);
    const gfx::FontList& font = label_->font_list();
    label_->SetFontList(WithTextSize(font, kFontSize));
  }

  if (has_action) {
    button_ = AddChildView(std::make_unique<ToastActionButton>(
        base::BindRepeating(&ToastView::RunAction, base::Unretained(toast)),
        spec.action_label));
  }
}

void ToastPill::OnMouseEntered(const ui::MouseEvent& event) {
  toast_->OnPillHovered(true);
}

void ToastPill::OnMouseExited(const ui::MouseEvent& event) {
  toast_->OnPillHovered(false);
}

}  // namespace

void ShowToast(BrowserWindowInterface* browser, ToastSpec spec) {
  if (!browser) {
    return;
  }
  const bool has_action = !spec.odometer && !spec.action_label.empty() &&
                          !spec.action.is_null();
  if (!has_action) {
    Profile* const profile = browser->GetProfile();
    if (!profile || !profile->GetPrefs()->GetBoolean(prefs::kToastsEnabled)) {
      return;
    }
  }
  BrowserElementsViews* const elements = BrowserElementsViews::From(browser);
  if (!elements) {
    return;
  }
  views::View* const browser_view = elements->GetView(kBrowserViewElementId);
  if (!browser_view || !browser_view->GetWidget()) {
    return;
  }
  views::View* contents = elements->GetView(kMultiContentsViewElementId);
  if (contents && contents->GetWidget() != browser_view->GetWidget()) {
    contents = nullptr;
  }
  // One toast at a time: a new one replaces the one showing, or updates an
  // odometer toast.
  for (views::View* child : browser_view->children()) {
    if (ToastView* const toast = views::AsViewClass<ToastView>(child);
        toast && toast->CanUpdate(spec)) {
      toast->Update(spec);
      return;
    }
  }
  for (views::View* child : browser_view->children()) {
    if (ToastView* const toast = views::AsViewClass<ToastView>(child)) {
      toast->CloseNow();
    }
  }
  ToastView* const toast = browser_view->AddChildView(
      std::make_unique<ToastView>(browser_view, contents, std::move(spec)));
  toast->Start();
}

}  // namespace rime
