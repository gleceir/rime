// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/split_pane_header_view.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/favicon/favicon_utils.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/rime/aside_metrics.h"
#include "chrome/browser/ui/views/rime/caption_color.h"
#include "chrome/browser/ui/views/rime/page_color.h"
#include "chrome/browser/ui/views/rime/split_pane_drag.h"
#include "chrome/browser/ui/views/rime/split_pane_menu.h"
#include "chrome/browser/ui/views/rime/tab_row_icons.h"
#include "components/favicon/content/content_favicon_driver.h"
#include "components/prefs/pref_service.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/cursor/cursor.h"
#include "ui/base/cursor/mojom/cursor_type.mojom-shared.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/text_utils.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/favicon_size.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/image/image.h"
#include "ui/strings/grit/ui_strings.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/background.h"
#include "ui/views/controls/label.h"
#include "ui/views/view_utils.h"

namespace rime {

namespace {

// The grip, two columns of three dots as in Dia, and where it sits.
constexpr int kGripDot = 2;
constexpr int kGripSpacing = 3;
constexpr int kGripWidth = 2 * kGripDot + kGripSpacing;

constexpr int kLeadingPadding = 13;
constexpr int kGripToIcon = 11;
constexpr int kIconToTitle = 8;
constexpr int kTitleToClose = 8;
constexpr int kTrailingPadding = 8;
constexpr int kCloseButtonSize = kTabCloseButtonSize;
constexpr int kCloseIconSize = kTabCloseButtonSize;

// How strong the parts of the header are against its color.
constexpr SkAlpha kTitleAlpha = 0xA6;
constexpr SkAlpha kCloseAlpha = 0x8C;

// The two-step close, as in Dia's CloseConfirmationView: the pill's label,
// how long it waits for the second click, and how fast it widens.
constexpr char16_t kConfirmCloseLabel[] = u"Close?";
constexpr char16_t kConfirmCloseAccessibleName[] = u"Click again to close";
constexpr base::TimeDelta kConfirmCloseTimeout = base::Seconds(3);
constexpr base::TimeDelta kConfirmCloseDuration = base::Milliseconds(150);
constexpr int kConfirmLabelSize = 12;
constexpr int kConfirmLeadingPadding = 10;

// The close button's background, which the header paints: a hover square as
// on a tab, or the "Close?" pill.
class CloseButtonBackground : public views::Background {
 public:
  explicit CloseButtonBackground(const SplitPaneHeaderView* header)
      : header_(header) {}

  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    if (const auto* const button = views::AsViewClass<views::Button>(view)) {
      header_->PaintCloseButtonBackground(canvas, *button);
    }
  }

 private:
  const raw_ptr<const SplitPaneHeaderView> header_;
};

gfx::FontList GetConfirmFontList(const gfx::FontList& base) {
  return base.DeriveWithSizeDelta(kConfirmLabelSize - base.GetFontSize())
      .DeriveWithWeight(gfx::Font::Weight::MEDIUM);
}

}  // namespace

SplitPaneHeaderView::SplitPaneHeaderView(TabStripModel* tab_strip_model)
    : tab_strip_model_(tab_strip_model) {
  favicon_ = AddChildView(std::make_unique<views::ImageView>());
  favicon_->SetCanProcessEventsWithinSubtree(false);
  title_ = AddChildView(std::make_unique<views::Label>());
  title_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  title_->SetElideBehavior(gfx::FADE_TAIL);
  title_->SetAutoColorReadabilityEnabled(false);
  title_->SetBackgroundColor(SK_ColorTRANSPARENT);
  title_->SetSubpixelRenderingEnabled(false);
  title_->SetCanProcessEventsWithinSubtree(false);
  close_button_ = AddChildView(std::make_unique<views::ImageButton>(
      base::BindRepeating(&SplitPaneHeaderView::OnClosePressed,
                          base::Unretained(this))));
  // The icon keeps to the trailing end while the button widens into the
  // "Close?" pill.
  close_button_->SetImageHorizontalAlignment(views::ImageButton::ALIGN_RIGHT);
  close_button_->SetImageVerticalAlignment(views::ImageButton::ALIGN_MIDDLE);
  close_button_->GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_APP_CLOSE));
  close_button_->SetTooltipText(l10n_util::GetStringUTF16(IDS_APP_CLOSE));
  close_button_->SetBackground(std::make_unique<CloseButtonBackground>(this));
  close_state_subscription_ = close_button_->AddStateChangedCallback(
      base::BindRepeating(&SplitPaneHeaderView::OnCloseButtonStateChanged,
                          base::Unretained(this)));
  confirm_animation_.SetSlideDuration(kConfirmCloseDuration);
  confirm_animation_.SetTweenType(gfx::Tween::EASE_OUT);
  set_context_menu_controller(this);
  SetVisible(false);
}

SplitPaneHeaderView::~SplitPaneHeaderView() = default;

void SplitPaneHeaderView::SetContents(content::WebContents* contents) {
  if (web_contents() == contents) {
    return;
  }
  SetConfirmingClose(false);
  confirm_animation_.Reset();
  InvalidateLayout();
  Observe(contents);
  favicon_observation_.Reset();
  if (contents) {
    if (auto* const driver =
            favicon::ContentFaviconDriver::FromWebContents(contents)) {
      favicon_observation_.Observe(driver);
    }
  }
  Update();
}

void SplitPaneHeaderView::SetTrailingReserve(int reserve) {
  if (trailing_reserve_ == reserve) {
    return;
  }
  trailing_reserve_ = reserve;
  InvalidateLayout();
  UpdateCaptionColor();
}

void SplitPaneHeaderView::SetGlass(bool glass) {
  if (glass_ == glass) {
    return;
  }
  glass_ = glass;
  Update();
  UpdateCaptionColor();
  SchedulePaint();
}

void SplitPaneHeaderView::UpdateCaptionColor() {
  std::optional<SkColor> color;
  if (GetVisible() && trailing_reserve_ > 0 && GetColorProvider()) {
    color = GetForegroundColor();
  }
  SetCaptionButtonColorOverride(GetWidget(), color);
}

void SplitPaneHeaderView::VisibilityChanged(views::View* starting_from,
                                            bool is_visible) {
  if (!is_visible) {
    SetConfirmingClose(false);
    confirm_animation_.Reset();
  }
  UpdateCaptionColor();
}

void SplitPaneHeaderView::RemovedFromWidget() {
  SetCaptionButtonColorOverride(GetWidget(), std::nullopt);
}

void SplitPaneHeaderView::Layout(PassKey) {
  const gfx::Rect bounds = GetLocalBounds();
  const int center_y = bounds.CenterPoint().y();
  int x = kLeadingPadding + kGripWidth + kGripToIcon;
  favicon_->SetBounds(x, center_y - gfx::kFaviconSize / 2, gfx::kFaviconSize,
                      gfx::kFaviconSize);
  x += gfx::kFaviconSize + kIconToTitle;
  // The button widens toward the title as it turns into the "Close?" pill.
  const int close_width = gfx::Tween::IntValueBetween(
      confirm_animation_.GetCurrentValue(), kCloseButtonSize,
      GetConfirmWidth());
  const int close_right = bounds.right() - trailing_reserve_ - kTrailingPadding;
  const int close_x = std::max(x, close_right - close_width);
  close_button_->SetBounds(close_x, center_y - kCloseButtonSize / 2,
                           std::max(kCloseButtonSize, close_right - close_x),
                           kCloseButtonSize);
  const int title_height = title_->GetPreferredSize().height();
  title_->SetBounds(x, center_y - title_height / 2,
                    std::max(0, close_x - kTitleToClose - x), title_height);
}

void SplitPaneHeaderView::OnPaint(gfx::Canvas* canvas) {
  // The top of the page's card: rounded at the top, and square where the
  // page continues below.
  const float radius = kPagePanelCornerRadius;
  const SkVector radii[4] = {
      {radius, radius}, {radius, radius}, {0, 0}, {0, 0}};
  SkRRect rrect;
  rrect.setRectRadii(gfx::RectFToSkRect(gfx::RectF(GetLocalBounds())), radii);
  if (!glass_) {
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(GetHeaderColor());
    canvas->sk_canvas()->drawRRect(rrect, flags);
  }

  PaintSplitGrip(canvas, GetGripCenter(),
                 GetPageColorForeground(GetHeaderColor()),
                 grip_hovered_ || grip_pressed_);
}

gfx::PointF SplitPaneHeaderView::GetGripCenter() const {
  return gfx::PointF(kLeadingPadding + kGripWidth / 2.0f, height() / 2.0f);
}

bool SplitPaneHeaderView::IsOnGrip(const gfx::Point& point) const {
  gfx::RectF chip = GetSplitGripChipBounds(GetGripCenter());
  chip.Outset(2);
  return chip.Contains(gfx::PointF(point));
}

void SplitPaneHeaderView::SetGripHovered(bool hovered) {
  if (grip_hovered_ == hovered) {
    return;
  }
  grip_hovered_ = hovered;
  SchedulePaint();
}

bool SplitPaneHeaderView::OnMousePressed(const ui::MouseEvent& event) {
  if (!event.IsOnlyLeftMouseButton()) {
    return true;
  }
  SplitPaneDrag* const drag = SplitPaneDrag::ForView(this);
  if (drag && web_contents() && IsOnGrip(event.location())) {
    // The grip moves the focus on release, if the press doesn't become a drag.
    grip_pressed_ = true;
    gfx::Point point = event.location();
    views::View::ConvertPointToScreen(this, &point);
    drag->Press(web_contents(), point);
    SchedulePaint();
    return true;
  }
  Activate();
  return true;
}

bool SplitPaneHeaderView::OnMouseDragged(const ui::MouseEvent& event) {
  if (grip_pressed_) {
    if (SplitPaneDrag* const drag = SplitPaneDrag::ForView(this)) {
      gfx::Point point = event.location();
      views::View::ConvertPointToScreen(this, &point);
      drag->Drag(point);
    }
  }
  return true;
}

void SplitPaneHeaderView::OnMouseReleased(const ui::MouseEvent& event) {
  if (!grip_pressed_) {
    return;
  }
  grip_pressed_ = false;
  SchedulePaint();
  SplitPaneDrag* const drag = SplitPaneDrag::ForView(this);
  gfx::Point point = event.location();
  views::View::ConvertPointToScreen(this, &point);
  if (!drag || !drag->Release(point)) {
    Activate();
  }
}

void SplitPaneHeaderView::OnMouseCaptureLost() {
  if (!grip_pressed_) {
    return;
  }
  grip_pressed_ = false;
  SchedulePaint();
  if (SplitPaneDrag* const drag = SplitPaneDrag::ForView(this)) {
    drag->Cancel();
  }
}

void SplitPaneHeaderView::OnMouseMoved(const ui::MouseEvent& event) {
  SetGripHovered(IsOnGrip(event.location()));
}

void SplitPaneHeaderView::OnMouseExited(const ui::MouseEvent& event) {
  SetGripHovered(false);
}

ui::Cursor SplitPaneHeaderView::GetCursor(const ui::MouseEvent& event) {
  if (grip_pressed_ || IsOnGrip(event.location())) {
    return ui::mojom::CursorType::kMove;
  }
  return views::View::GetCursor(event);
}

void SplitPaneHeaderView::OnThemeChanged() {
  views::View::OnThemeChanged();
  Update();
}

void SplitPaneHeaderView::TitleWasSet(content::NavigationEntry* entry) {
  Update();
}

void SplitPaneHeaderView::PrimaryPageChanged(content::Page& page) {
  Update();
}

void SplitPaneHeaderView::DidStopLoading() {
  Update();
}

void SplitPaneHeaderView::DidChangeThemeColor() {
  Update();
}

void SplitPaneHeaderView::OnBackgroundColorChanged() {
  Update();
}

void SplitPaneHeaderView::WebContentsDestroyed() {
  favicon_observation_.Reset();
  Observe(nullptr);
}

void SplitPaneHeaderView::OnFaviconUpdated(
    favicon::FaviconDriver* favicon_driver,
    NotificationIconType notification_icon_type,
    const GURL& icon_url,
    bool icon_url_changed,
    const gfx::Image& image) {
  Update();
}

void SplitPaneHeaderView::Update() {
  if (!GetColorProvider()) {
    return;
  }
  const SkColor foreground = GetPageColorForeground(GetHeaderColor());
  content::WebContents* const contents = web_contents();

  ui::ImageModel icon;
  if (contents) {
    if (auto* const driver =
            favicon::ContentFaviconDriver::FromWebContents(contents);
        driver && !driver->GetFavicon().IsEmpty()) {
      icon = ui::ImageModel::FromImage(driver->GetFavicon());
      // Built-in pages' icons are grey, and the tab strip recolors them to
      // suit the tabs; so does the header, to suit itself.
      if (favicon::ShouldThemifyFaviconForEntry(
              contents->GetController().GetLastCommittedEntry())) {
        const SkColor header = GetHeaderColor();
        icon = ui::ImageModel::FromImageSkia(favicon::ThemeFavicon(
            *driver->GetFavicon().ToImageSkia(), foreground, header, header));
      }
    }
  }
  if (icon.IsEmpty()) {
    icon = ui::ImageModel::FromVectorIcon(
        vector_icons::kGlobeIcon, SkColorSetA(foreground, kTitleAlpha),
        gfx::kFaviconSize);
  }
  favicon_->SetImage(icon);

  title_->SetText(contents ? contents->GetTitle() : std::u16string());
  title_->SetEnabledColor(SkColorSetA(foreground, kTitleAlpha));

  // On the "Close?" pill, the icon takes the pill's foreground.
  const SkColor close_foreground =
      confirming_close_ ? GetPageColorForeground(GetConfirmColor())
                        : foreground;
  close_button_->SetImageModel(
      views::Button::STATE_NORMAL,
      ui::ImageModel::FromVectorIcon(
          kTabCloseIcon,
          confirming_close_ ? close_foreground
                            : SkColorSetA(foreground, kCloseAlpha),
          kCloseIconSize));
  close_button_->SetImageModel(
      views::Button::STATE_HOVERED,
      ui::ImageModel::FromVectorIcon(kTabCloseIcon, close_foreground,
                                     kCloseIconSize));
  close_button_->SetImageModel(
      views::Button::STATE_PRESSED,
      ui::ImageModel::FromVectorIcon(kTabCloseIcon, close_foreground,
                                     kCloseIconSize));
  UpdateCaptionColor();
  SchedulePaint();
}

SkColor SplitPaneHeaderView::GetForegroundColor() const {
  return GetPageColorForeground(GetHeaderColor());
}

SkColor SplitPaneHeaderView::GetHeaderColor() const {
  // Over a glass page, the opaque stand-in for the darkened material, so the
  // title and icons suit it.
  if (glass_) {
    const ui::ColorProvider* const color_provider = GetColorProvider();
    return GetGlassPageColor(
        !color_provider ||
        color_utils::IsDark(color_provider->GetColor(ui::kColorFrameActive)));
  }
  return GetSplitPaneHeaderColor(web_contents(), GetColorProvider());
}

SkColor GetSplitPaneHeaderColor(content::WebContents* contents,
                                const ui::ColorProvider* color_provider) {
  // A translucent color would show the window material through the header
  // but not through the page.
  if (contents) {
    auto opaque = [](std::optional<SkColor> color) {
      return color && SkColorGetA(*color) == SK_AlphaOPAQUE ? color
                                                            : std::nullopt;
    };
    const std::optional<SkColor> theme_color =
        opaque(contents->GetThemeColor());
    const std::optional<SkColor> background =
        opaque(contents->GetBackgroundColor());
    if (theme_color && background &&
        color_utils::IsDark(*theme_color) !=
            color_utils::IsDark(*background)) {
      return *background;
    }
    if (theme_color) {
      return *theme_color;
    }
    if (background) {
      return *background;
    }
  }
  return color_provider ? color_provider->GetColor(kColorToolbar)
                        : SK_ColorWHITE;
}

void SplitPaneHeaderView::Activate() {
  content::WebContents* const contents = web_contents();
  if (!contents) {
    return;
  }
  const int index = tab_strip_model_->GetIndexOfWebContents(contents);
  if (index == TabStripModel::kNoTab) {
    return;
  }
  tab_strip_model_->ActivateTabAt(index);
  contents->Focus();
}

void SplitPaneHeaderView::OnClosePressed() {
  if (confirming_close_ || !ShouldConfirmClose()) {
    SetConfirmingClose(false);
    CloseTab();
    return;
  }
  SetConfirmingClose(true);
}

bool SplitPaneHeaderView::ShouldConfirmClose() const {
  Profile* const profile = tab_strip_model_->profile();
  return profile &&
         profile->GetPrefs()->GetBoolean(prefs::kSplitConfirmClose);
}

void SplitPaneHeaderView::SetConfirmingClose(bool confirming) {
  if (confirming_close_ == confirming) {
    return;
  }
  confirming_close_ = confirming;
  confirm_timer_.Stop();
  if (confirming) {
    confirm_timer_.Start(
        FROM_HERE, kConfirmCloseTimeout,
        base::BindOnce(&SplitPaneHeaderView::SetConfirmingClose,
                       base::Unretained(this), false));
  }
  const std::u16string name = confirming
                                  ? std::u16string(kConfirmCloseAccessibleName)
                                  : l10n_util::GetStringUTF16(IDS_APP_CLOSE);
  close_button_->GetViewAccessibility().SetName(name);
  close_button_->SetTooltipText(confirming ? std::u16string() : name);

  if (!gfx::Animation::ShouldRenderRichAnimation()) {
    confirm_animation_.Reset(confirming ? 1.0 : 0.0);
    InvalidateLayout();
  } else if (confirming) {
    confirm_animation_.Show();
  } else {
    confirm_animation_.Hide();
  }
  Update();
}

void SplitPaneHeaderView::OnCloseButtonStateChanged() {
  // Moving the pointer off the pill puts it back.
  if (confirming_close_ &&
      close_button_->GetState() == views::Button::STATE_NORMAL &&
      !close_button_->IsMouseHovered()) {
    SetConfirmingClose(false);
  }
}

SkColor SplitPaneHeaderView::GetConfirmColor() const {
  const ui::ColorProvider* const color_provider = GetColorProvider();
  return color_provider
             ? color_provider->GetColor(ui::kColorAlertHighSeverity)
             : SkColorSetRGB(0xC4, 0x2B, 0x1C);
}

int SplitPaneHeaderView::GetConfirmWidth() const {
  return kConfirmLeadingPadding +
         gfx::GetStringWidth(kConfirmCloseLabel,
                             GetConfirmFontList(title_->font_list())) +
         kCloseButtonSize;
}

void SplitPaneHeaderView::PaintCloseButtonBackground(
    gfx::Canvas* canvas,
    const views::Button& button) const {
  const gfx::RectF bounds(button.GetLocalBounds());
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  const double progress = confirm_animation_.GetCurrentValue();
  if (progress > 0) {
    // The pill fades in from the hover square as it widens, and rounds off.
    const SkColor color = GetConfirmColor();
    flags.setColor(SkColorSetA(
        color, gfx::Tween::IntValueBetween(progress, 0, SkColorGetA(color))));
    canvas->DrawRoundRect(
        bounds,
        gfx::Tween::FloatValueBetween(progress, kTabCloseButtonCornerRadius,
                                      bounds.height() / 2),
        flags);
    const gfx::Rect label_bounds(
        kConfirmLeadingPadding, 0,
        button.width() - kConfirmLeadingPadding - kCloseButtonSize,
        button.height());
    if (label_bounds.width() > 0) {
      gfx::ScopedCanvas scoped_canvas(canvas);
      canvas->ClipRect(label_bounds);
      const SkColor label_color = GetPageColorForeground(color);
      canvas->DrawStringRectWithFlags(
          kConfirmCloseLabel, GetConfirmFontList(title_->font_list()),
          SkColorSetA(label_color, gfx::Tween::IntValueBetween(
                                       progress, 0, SkColorGetA(label_color))),
          label_bounds, gfx::Canvas::TEXT_ALIGN_LEFT | gfx::Canvas::NO_ELLIPSIS);
    }
    return;
  }
  if (button.GetState() != views::Button::STATE_HOVERED &&
      button.GetState() != views::Button::STATE_PRESSED) {
    return;
  }
  flags.setColor(SkColorSetA(
      GetForegroundColor(),
      button.GetState() == views::Button::STATE_PRESSED ? 0x24 : 0x14));
  canvas->DrawRoundRect(bounds, kTabCloseButtonCornerRadius, flags);
}

void SplitPaneHeaderView::AnimationProgressed(const gfx::Animation* animation) {
  InvalidateLayout();
  close_button_->SchedulePaint();
}

void SplitPaneHeaderView::AnimationEnded(const gfx::Animation* animation) {
  InvalidateLayout();
  close_button_->SchedulePaint();
}

void SplitPaneHeaderView::ShowContextMenuForViewImpl(
    views::View* source,
    const gfx::Point& point,
    ui::mojom::MenuSourceType source_type) {
  if (!web_contents()) {
    return;
  }
  if (SplitPaneDrag* const drag = SplitPaneDrag::ForView(this);
      drag && drag->IsDragging()) {
    return;
  }
  if (!menu_) {
    menu_ = std::make_unique<SplitPaneMenu>();
  }
  menu_->Show(this, tab_strip_model_, web_contents(), point, source_type);
}

void SplitPaneHeaderView::CloseTab() {
  content::WebContents* const contents = web_contents();
  if (!contents) {
    return;
  }
  const int index = tab_strip_model_->GetIndexOfWebContents(contents);
  if (index == TabStripModel::kNoTab) {
    return;
  }
  tab_strip_model_->CloseWebContentsAt(index,
                                       TabCloseTypes::CLOSE_USER_GESTURE);
}

BEGIN_METADATA(SplitPaneHeaderView)
END_METADATA

}  // namespace rime
