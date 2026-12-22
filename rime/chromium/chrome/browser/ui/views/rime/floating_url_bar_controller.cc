// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/floating_url_bar_controller.h"

#include <algorithm>
#include <memory>
#include <string>

#include "base/auto_reset.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/omnibox/omnibox_view.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/views/rime/page_color.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "components/vector_icons/vector_icons.h"
#include "components/prefs/pref_service.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/events/event.h"
#include "ui/events/event_handler.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/widget/widget.h"

namespace rime {
namespace {

constexpr int kCardCornerRadius = 12;
constexpr int kCardPadding = 6;
constexpr int kShadowElevation = 16;
constexpr int kMinCardWidth = 420;
constexpr int kMaxCardWidth = 760;
constexpr int kEdgeMargin = 16;

// The bar for a new tab is laid out as on Rime's new tab page (app.css in
// new-tab-page.patch): the mark, then the box, centered a little above the
// middle of the page.
constexpr int kNewTabLogoSize = 56;
constexpr int kNewTabLogoGap = 28;
constexpr int kNewTabBoxHeight = 48;
constexpr int kNewTabBoxMaxWidth = 560;
constexpr int kNewTabBoxSideMargin = 32;
constexpr int kNewTabBoxRadius = 12;
constexpr int kNewTabBoxPadding = 8;
// The page's bottom padding, as a share of its height.
constexpr float kNewTabRaise = 0.08f;

// The new tab page's colors: the frost mark, and a translucent box with a
// faint outline.
struct NewTabColors {
  SkColor logo_top;
  SkColor logo_bottom;
  SkColor box;
  SkColor box_border;
};

NewTabColors GetNewTabColors(bool dark) {
  if (dark) {
    return {SkColorSetRGB(0xEA, 0xF7, 0xFC), SkColorSetRGB(0x8E, 0xC9, 0xDD),
            SkColorSetA(SK_ColorWHITE, 0x0F), SkColorSetA(SK_ColorWHITE, 0x14)};
  }
  return {SkColorSetRGB(0x8C, 0xCB, 0xE0), SkColorSetRGB(0x2A, 0x84, 0xA4),
          SkColorSetA(SK_ColorWHITE, 0x8C), SkColorSetA(SK_ColorBLACK, 0x12)};
}

gfx::ShadowValues GetCardShadows() {
  return gfx::ShadowValue::MakeShadowValues(
      kShadowElevation, SkColorSetA(SK_ColorBLACK, 0x3D),
      SkColorSetA(SK_ColorBLACK, 0x1F));
}

// Keeps the location bar's slot in the toolbar while the bar floats.
class LocationBarPlaceholder : public views::View {
  METADATA_HEADER(LocationBarPlaceholder, views::View)

 public:
  LocationBarPlaceholder() = default;
  ~LocationBarPlaceholder() override = default;
};

BEGIN_METADATA(LocationBarPlaceholder)
END_METADATA

}  // namespace

// The card the location bar floats in. It sits on its own layer at the top of
// the browser view, with room around the card for its shadow.
//
// For a new tab on the window material it looks like the new tab page instead:
// it covers the page, which is hidden behind the material meanwhile, with the
// frost mark over a translucent box. Clicking beside the box closes it.
class FloatingUrlBarHost : public views::View {
  METADATA_HEADER(FloatingUrlBarHost, views::View)

 public:
  explicit FloatingUrlBarHost(FloatingUrlBarController* controller)
      : controller_(controller), escape_handler_(controller) {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    SetVisible(false);
    // Sees key events on their way to the omnibox, which keeps Escape to
    // itself.
    AddPreTargetHandler(&escape_handler_);
  }
  FloatingUrlBarHost(const FloatingUrlBarHost&) = delete;
  FloatingUrlBarHost& operator=(const FloatingUrlBarHost&) = delete;
  ~FloatingUrlBarHost() override { RemovePreTargetHandler(&escape_handler_); }

  // Whether the bar looks like the new tab page.
  bool IsNewTabStyle() const {
    return controller_->IsOpeningNewTab() && IsGlassPage(GetWidget());
  }

  // The card's bounds in this view.
  gfx::Rect GetCardBounds() const {
    if (IsNewTabStyle()) {
      const gfx::Rect area = GetLocalBounds();
      const int width =
          std::max(0, std::min(kNewTabBoxMaxWidth,
                               area.width() - 2 * kNewTabBoxSideMargin));
      return gfx::Rect(area.x() + (area.width() - width) / 2,
                       GetLogoBounds().bottom() + kNewTabLogoGap, width,
                       kNewTabBoxHeight);
    }
    gfx::Rect card = GetLocalBounds();
    card.Inset(-gfx::ShadowValue::GetMargin(GetCardShadows()));
    return card;
  }

  // views::View:
  void Layout(PassKey) override {
    if (children().empty()) {
      return;
    }
    gfx::Rect bounds = GetCardBounds();
    if (IsNewTabStyle()) {
      // The location bar keeps its own height, centered in the box.
      const int height = std::min(
          bounds.height(), children().front()->GetPreferredSize().height());
      bounds.Inset(gfx::Insets::VH((bounds.height() - height) / 2,
                                   kNewTabBoxPadding));
    } else {
      bounds.Inset(kCardPadding);
    }
    children().front()->SetBoundsRect(bounds);
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const ui::ColorProvider* const color_provider = GetColorProvider();
    if (IsNewTabStyle()) {
      // The material's darkness follows the frame color, as in
      // BrowserFrameViewWin::OnPaint().
      const NewTabColors colors = GetNewTabColors(color_utils::IsDark(
          color_provider->GetColor(ui::kColorFrameActive)));
      PaintLogo(canvas, colors);
      const gfx::RectF box(GetCardBounds());
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setColor(colors.box);
      canvas->DrawRoundRect(box, kNewTabBoxRadius, flags);
      gfx::RectF outline = box;
      outline.Inset(0.5f);
      flags.setStyle(cc::PaintFlags::kStroke_Style);
      flags.setStrokeWidth(1);
      flags.setColor(colors.box_border);
      canvas->DrawRoundRect(outline, kNewTabBoxRadius - 0.5f, flags);
      return;
    }
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(color_provider->GetColor(kColorOmniboxResultsBackground));
    flags.setLooper(gfx::CreateShadowDrawLooper(GetCardShadows()));
    canvas->DrawRoundRect(GetCardBounds(), kCardCornerRadius, flags);
  }

  bool OnMousePressed(const ui::MouseEvent& event) override {
    // Only the new tab style covers the page; a click on it beside the box is
    // a click on the page, which closes the bar.
    if (!IsNewTabStyle() || GetCardBounds().Contains(event.location())) {
      return false;
    }
    controller_->Close(/*focus_page=*/true);
    return true;
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    // The new tab style comes and goes with the window material.
    controller_->UpdateBounds();
    InvalidateLayout();
    SchedulePaint();
  }

 private:
  gfx::Rect GetLogoBounds() const {
    const gfx::Rect area = GetLocalBounds();
    const int group = kNewTabLogoSize + kNewTabLogoGap + kNewTabBoxHeight;
    const int space =
        area.height() - static_cast<int>(area.height() * kNewTabRaise);
    return gfx::Rect(area.x() + (area.width() - kNewTabLogoSize) / 2,
                     area.y() + std::max(0, (space - group) / 2),
                     kNewTabLogoSize, kNewTabLogoSize);
  }

  // Draws Rime's mark with the frost gradient running down it.
  void PaintLogo(gfx::Canvas* canvas, const NewTabColors& colors) {
    const gfx::Rect logo = GetLogoBounds();
    // The icon leaves a unit of its 56 unit canvas around the mark.
    const int icon_size = kNewTabLogoSize * 56 / 54;
    const gfx::ImageSkia mark = gfx::CreateVectorIcon(
        vector_icons::kProductIcon, icon_size, SK_ColorWHITE);
    const gfx::Point origin(logo.CenterPoint().x() - icon_size / 2,
                            logo.CenterPoint().y() - icon_size / 2);

    cc::PaintCanvas* const paint_canvas = canvas->sk_canvas();
    const SkRect layer_bounds = gfx::RectToSkRect(logo);
    paint_canvas->saveLayer(layer_bounds, cc::PaintFlags());
    canvas->DrawImageInt(mark, origin.x(), origin.y());
    cc::PaintFlags gradient;
    gradient.setBlendMode(SkBlendMode::kSrcIn);
    gradient.setShader(gfx::CreateGradientShader(
        logo.top_center(), logo.bottom_center(), colors.logo_top,
        colors.logo_bottom));
    paint_canvas->drawRect(layer_bounds, gradient);
    paint_canvas->restore();
  }

  // Closes the bar on Escape.
  class EscapeHandler : public ui::EventHandler {
   public:
    explicit EscapeHandler(FloatingUrlBarController* controller)
        : controller_(controller) {}

    // ui::EventHandler:
    void OnKeyEvent(ui::KeyEvent* event) override {
      if (event->type() == ui::EventType::kKeyPressed &&
          event->key_code() == ui::VKEY_ESCAPE && event->flags() == 0) {
        event->StopPropagation();
        // Typed text is kept for the next time the bar opens.
        controller_->Close(/*focus_page=*/true);
      }
    }

   private:
    const raw_ptr<FloatingUrlBarController> controller_;
  };

  const raw_ptr<FloatingUrlBarController> controller_;
  EscapeHandler escape_handler_;
};

BEGIN_METADATA(FloatingUrlBarHost)
END_METADATA

FloatingUrlBarController::FloatingUrlBarController(BrowserView* browser_view)
    : FloatingUrlBar(browser_view->browser()), browser_view_(browser_view) {
  host_ = browser_view_->AddChildView(
      std::make_unique<FloatingUrlBarHost>(this));
  focus_manager_ = browser_view_->GetFocusManager();
  if (focus_manager_) {
    focus_manager_->AddFocusChangeListener(this);
  }
  if (views::View* contents = browser_view_->contents_container()) {
    contents_observation_.Observe(contents);
  }
  if (views::Widget* widget = browser_view_->GetWidget()) {
    widget_observation_.Observe(widget);
  }
}

FloatingUrlBarController::~FloatingUrlBarController() {
  destroying_ = true;
  Close(/*focus_page=*/false);
  if (focus_manager_) {
    focus_manager_->RemoveFocusChangeListener(this);
  }
  if (host_ && host_->parent()) {
    host_->parent()->RemoveChildViewT(host_.ExtractAsDangling());
  }
}

UrlBarFloatMode FloatingUrlBarController::GetMode() const {
  return GetUrlBarFloatMode(browser_view_->GetProfile()->GetPrefs());
}

LocationBarView* FloatingUrlBarController::GetLocationBar() const {
  return browser_view_->GetLocationBarView();
}

bool FloatingUrlBarController::CanFloat() const {
  if (!widget_observation_.IsObserving() ||
      GetMode() == UrlBarFloatMode::kNormal ||
      browser_view_->browser()->GetType() !=
          BrowserWindowInterface::TYPE_NORMAL ||
      browser_view_->IsFullscreen()) {
    return false;
  }
  LocationBarView* const location_bar = GetLocationBar();
  return location_bar && location_bar->parent() &&
         browser_view_->contents_container() &&
         !browser_view_->contents_container()->bounds().IsEmpty();
}

bool FloatingUrlBarController::ShowForNewTab() {
  if (!CanFloat()) {
    return false;
  }
  if (is_floating() && reason_ != Reason::kNewTab) {
    Close(/*focus_page=*/false);
  }
  Float(Reason::kNewTab);
  // The omnibox can only take focus in the active window.
  browser_view_->GetWidget()->Activate();
  LocationBarView* const location_bar = GetLocationBar();
  location_bar->FocusLocation(/*is_user_initiated=*/true,
                              /*clear_focus_if_failed=*/false);
  // Start from what was typed last time, if the bar was closed without going
  // anywhere.
  OmniboxView* const omnibox = location_bar->omnibox_view();
  omnibox->SetUserText(new_tab_draft_);
  omnibox->SelectAll(/*reversed=*/true);
  return true;
}

bool FloatingUrlBarController::ShowForFocus() {
  if (!CanFloat()) {
    return false;
  }
  if (!is_floating()) {
    Float(Reason::kFocus);
  }
  GetLocationBar()->FocusLocation(/*is_user_initiated=*/true,
                                  /*clear_focus_if_failed=*/true);
  return true;
}

bool FloatingUrlBarController::IsOpeningNewTab() const {
  return is_floating() && reason_ == Reason::kNewTab;
}

void FloatingUrlBarController::Float(Reason reason) {
  reason_ = reason;
  if (is_floating()) {
    return;
  }
  LocationBarView* const location_bar = GetLocationBar();
  views::View* const toolbar = location_bar->parent();

  // The placeholder stands in for the location bar in the toolbar's layout.
  auto placeholder = std::make_unique<LocationBarPlaceholder>();
  placeholder->SetPreferredSize(location_bar->size());
  if (const views::FlexSpecification* flex =
          location_bar->GetProperty(views::kFlexBehaviorKey)) {
    placeholder->SetProperty(views::kFlexBehaviorKey, *flex);
  }
  if (const gfx::Insets* margins =
          location_bar->GetProperty(views::kMarginsKey)) {
    placeholder->SetProperty(views::kMarginsKey, *margins);
  }

  {
    base::AutoReset<bool> moving(&moving_, true);
    const size_t index = toolbar->GetIndexOf(location_bar).value();
    placeholder_ =
        toolbar->AddChildViewAt(std::move(placeholder), index);
    // Moving the view within the widget keeps it attached, so the omnibox
    // keeps its state.
    host_->AddChildView(location_bar);
    browser_view_->ReorderChildView(host_, browser_view_->children().size());
    host_->SetVisible(true);
  }
  // The page colors follow, which can give the bar the new tab style.
  NotifyStateChanged();
  UpdateBounds();
  toolbar->InvalidateLayout();
}

void FloatingUrlBarController::Close(bool focus_page) {
  if (!is_floating()) {
    return;
  }
  LocationBarView* const location_bar = GetLocationBar();
  views::View* const toolbar = placeholder_->parent();
  const bool reverted = reason_ == Reason::kNewTab;

  {
    base::AutoReset<bool> moving(&moving_, true);
    const size_t index = toolbar->GetIndexOf(placeholder_).value();
    toolbar->AddChildViewAt(location_bar, index);
    toolbar->RemoveChildViewT(placeholder_.ExtractAsDangling());
    host_->SetVisible(false);
  }
  reason_ = Reason::kFocus;
  toolbar->InvalidateLayout();
  if (!destroying_) {
    NotifyStateChanged();
  }

  // A bar opened for a new tab was not about this page, so put the page's
  // address back, keeping what was typed for the next new tab. After a
  // navigation there's no input in progress, so the draft is cleared.
  if (reverted) {
    OmniboxView* const omnibox = location_bar->omnibox_view();
    new_tab_draft_ =
        location_bar->GetOmniboxController()->edit_model()
                ->user_input_in_progress()
            ? omnibox->GetText()
            : std::u16string();
    omnibox->RevertAll();
  }
  if (focus_page) {
    if (views::WebView* web_view = browser_view_->GetActiveContentsWebView()) {
      web_view->RequestFocus();
    }
  }
}

void FloatingUrlBarController::UpdateBounds() {
  // AddChildView() in the constructor themes the host, which calls this
  // before host_ is assigned.
  if (!host_) {
    return;
  }
  views::View* const contents = browser_view_->contents_container();
  if (!contents || !contents->parent()) {
    return;
  }
  const gfx::Rect area = views::View::ConvertRectToTarget(
      contents->parent(), browser_view_, contents->bounds());

  if (host_->IsNewTabStyle()) {
    // Covers the page, as the new tab page would.
    host_->SetBoundsRect(area);
    return;
  }

  const int max_width = std::max(0, area.width() - 2 * kEdgeMargin);
  const int width = std::min(
      max_width, std::clamp(area.width() * 11 / 20, kMinCardWidth,
                            kMaxCardWidth));
  const int height = GetLocationBar()->GetPreferredSize().height() +
                     2 * kCardPadding;
  // Zen floats its bar a little above the middle of the page, leaving room
  // for the suggestions below it.
  gfx::Rect bounds(area.x() + (area.width() - width) / 2,
                   area.y() + area.height() / 4, width, height);
  // GetMargin() is negative, so this grows the bounds to fit the shadow.
  bounds.Inset(gfx::ShadowValue::GetMargin(GetCardShadows()));
  host_->SetBoundsRect(bounds);
}

void FloatingUrlBarController::OnDidChangeFocus(views::View* focused_before,
                                                views::View* focused_now) {
  if (moving_) {
    return;
  }
  LocationBarView* const location_bar = GetLocationBar();
  if (!location_bar) {
    return;
  }
  const bool in_location_bar =
      focused_now && location_bar->Contains(focused_now);

  // The focus change is still being handled, so move views afterwards.
  if (is_floating() && !in_location_bar) {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&FloatingUrlBarController::CloseIfFocusLeft,
                                  weak_factory_.GetWeakPtr()));
  } else if (!is_floating() && in_location_bar &&
             GetMode() == UrlBarFloatMode::kAlways) {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&FloatingUrlBarController::FloatFocusedLocationBar,
                       weak_factory_.GetWeakPtr()));
  }
}

void FloatingUrlBarController::CloseIfFocusLeft() {
  LocationBarView* const location_bar = GetLocationBar();
  if (!is_floating() || !location_bar) {
    return;
  }
  views::View* const focused =
      focus_manager_ ? focus_manager_->GetFocusedView() : nullptr;
  // An inactive window has no focused view, so switching to another window
  // leaves the bar open for when the user comes back.
  if (focused ? !location_bar->Contains(focused)
              : browser_view_->GetWidget()->IsActive()) {
    Close(/*focus_page=*/false);
  }
}

void FloatingUrlBarController::FloatFocusedLocationBar() {
  LocationBarView* const location_bar = GetLocationBar();
  views::View* const focused =
      focus_manager_ ? focus_manager_->GetFocusedView() : nullptr;
  if (is_floating() || !location_bar || !focused ||
      !location_bar->Contains(focused) || !CanFloat()) {
    return;
  }
  Float(Reason::kFocus);
  // Moving the view took focus away from it.
  location_bar->FocusLocation(/*is_user_initiated=*/true,
                              /*clear_focus_if_failed=*/false);
}

void FloatingUrlBarController::OnViewBoundsChanged(views::View* observed_view) {
  if (is_floating()) {
    UpdateBounds();
  }
}

void FloatingUrlBarController::OnWidgetDestroying(views::Widget* widget) {
  destroying_ = true;
  Close(/*focus_page=*/false);
  if (focus_manager_) {
    focus_manager_->RemoveFocusChangeListener(this);
    focus_manager_ = nullptr;
  }
  contents_observation_.Reset();
  widget_observation_.Reset();
}

}  // namespace rime
