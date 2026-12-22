// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/floating_url_bar_controller.h"

#include <algorithm>
#include <memory>
#include <string>

#include "base/auto_reset.h"
#include "base/functional/bind.h"
#include "base/containers/flat_map.h"
#include "base/location.h"
#include "base/no_destructor.h"
#include "base/task/single_thread_task_runner.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/helium/helium_layout_state_controller.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/omnibox/omnibox_view.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/location_bar_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/views/rime/aside_metrics.h"
#include "chrome/browser/ui/views/rime/page_color.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/events/event.h"
#include "ui/events/event_handler.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/widget/widget.h"

namespace rime {
namespace {

// The floating bar is the new tab page's search box (app.css in
// new-tab-page.patch), lifted off the page: an acrylic box with a faint
// outline, floating a quarter of the way down the page, as in Zen.
constexpr int kBoxHeight = 48;
constexpr int kBoxMaxWidth = 560;
constexpr int kBoxSideMargin = 32;
constexpr int kBoxRadius = kFloatingUrlBarCornerRadius;
constexpr float kBoxBlurSigma = 30.0f;

// The box's acrylic: the blurred page under a tint, as the window's own
// acrylic is (Aside's #171717 dark tint in winui_backdrop_win.cc). Light only
// on a light theme, where the omnibox's text is dark.
struct BoxColors {
  SkColor fill;
  // The search box's own fill, over the acrylic.
  SkColor box;
  SkColor outline;
};

BoxColors GetBoxColors(bool dark) {
  // The new tab page's open box over its darkened acrylic: 9% white and an 8%
  // white outline (80% white and a 7% black outline on a light theme).
  if (dark) {
    return {SkColorSetARGB(0xCC, 0x17, 0x17, 0x17),
            SkColorSetA(SK_ColorWHITE, 0x17), SkColorSetA(SK_ColorWHITE, 0x14)};
  }
  return {SkColorSetARGB(0xCC, 0xF3, 0xF3, 0xF3),
          SkColorSetA(SK_ColorWHITE, 0xCC), SkColorSetA(SK_ColorBLACK, 0x12)};
}

// A soft drop shadow, so the box stands out from the page: a wide, low one
// and a tight one close to the box.
gfx::ShadowValues GetBoxShadows() {
  return {
      gfx::ShadowValue(gfx::Vector2d(0, 12), 48,
                       SkColorSetA(SK_ColorBLACK, 0x80)),
      gfx::ShadowValue(gfx::Vector2d(0, 2), 8,
                       SkColorSetA(SK_ColorBLACK, 0x4D)),
  };
}

// The location bars floating now, in any window, and their controllers.
base::flat_map<const LocationBar*, FloatingUrlBarController*>&
FloatingLocationBars() {
  static base::NoDestructor<
      base::flat_map<const LocationBar*, FloatingUrlBarController*>>
      bars;
  return *bars;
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

// The frosted box behind the location bar. It has a layer of its own, so the
// page behind it can be blurred and its corners clipped; the location bar's
// layer sits above it.
class FloatingUrlBarBox : public views::View {
  METADATA_HEADER(FloatingUrlBarBox, views::View)

 public:
  FloatingUrlBarBox() {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    layer()->SetBackgroundBlur(kBoxBlurSigma);
    layer()->SetRoundedCornerRadius(gfx::RoundedCornersF(kBoxRadius));
    layer()->SetIsFastRoundedCorner(true);
    SetCanProcessEventsWithinSubtree(false);
  }
  FloatingUrlBarBox(const FloatingUrlBarBox&) = delete;
  FloatingUrlBarBox& operator=(const FloatingUrlBarBox&) = delete;
  ~FloatingUrlBarBox() override = default;

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override {
    // Light or dark with the omnibox, so the text on it reads.
    const BoxColors colors = GetBoxColors(color_utils::IsDark(
        GetColorProvider()->GetColor(kColorOmniboxResultsBackground)));
    canvas->DrawColor(colors.fill);
    canvas->DrawColor(colors.box);
    gfx::RectF outline(GetLocalBounds());
    outline.Inset(0.5f);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1);
    flags.setColor(colors.outline);
    canvas->DrawRoundRect(outline, kBoxRadius - 0.5f, flags);
  }
};

BEGIN_METADATA(FloatingUrlBarBox)
END_METADATA

}  // namespace

// Holds the box and, while the bar floats, the location bar in it. It sits on
// its own layer at the top of the browser view, with room around the box for
// its shadow.
class FloatingUrlBarHost : public views::View {
  METADATA_HEADER(FloatingUrlBarHost, views::View)

 public:
  explicit FloatingUrlBarHost(FloatingUrlBarController* controller)
      : escape_handler_(controller) {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    SetVisible(false);
    AddChildView(std::make_unique<FloatingUrlBarBox>());
    // Sees key events on their way to the omnibox, which keeps Escape to
    // itself.
    AddPreTargetHandler(&escape_handler_);
  }
  FloatingUrlBarHost(const FloatingUrlBarHost&) = delete;
  FloatingUrlBarHost& operator=(const FloatingUrlBarHost&) = delete;
  ~FloatingUrlBarHost() override { RemovePreTargetHandler(&escape_handler_); }

  // The box's bounds in this view: all of it but the room for the shadow.
  gfx::Rect GetBoxBounds() const {
    gfx::Rect box = GetLocalBounds();
    box.Inset(-gfx::ShadowValue::GetMargin(GetBoxShadows()));
    return box;
  }

  // views::View:
  void Layout(PassKey) override {
    // The box fills it all, under the suggestions too while they're open.
    // The location bar fills the box's top, so the suggestions open right
    // under it.
    const gfx::Rect box = GetBoxBounds();
    gfx::Rect bar = box;
    bar.set_height(kBoxHeight);
    for (views::View* child : children()) {
      child->SetBoundsRect(child == children().front() ? box : bar);
    }
  }

  void OnPaint(gfx::Canvas* canvas) override {
    // Only the shadow: the box itself is see-through.
    const gfx::Rect box = GetBoxBounds();
    canvas->sk_canvas()->clipRRect(
        SkRRect::MakeRectXY(gfx::RectToSkRect(box), kBoxRadius, kBoxRadius),
        SkClipOp::kDifference, /*do_anti_alias=*/true);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(SK_ColorBLACK);
    flags.setLooper(gfx::CreateShadowDrawLooper(GetBoxShadows()));
    canvas->DrawRoundRect(box, kBoxRadius, flags);
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    SchedulePaint();
  }

 private:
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

  EscapeHandler escape_handler_;
};

BEGIN_METADATA(FloatingUrlBarHost)
END_METADATA

bool IsFloatingLocationBar(const LocationBar* location_bar) {
  return location_bar && FloatingLocationBars().contains(location_bar);
}

bool IsAnyLocationBarFloating() {
  return !FloatingLocationBars().empty();
}

void SetFloatingPanelHeight(const LocationBar* location_bar, int height) {
  const auto it = FloatingLocationBars().find(location_bar);
  if (it != FloatingLocationBars().end()) {
    it->second->SetPanelHeight(height);
  }
}

SkColor GetFloatingRowColor(bool dark, bool selected) {
  // --rime-ntp-row-selected and --rime-ntp-row-hovered in app.css.
  return dark ? SkColorSetA(SK_ColorWHITE, selected ? 0x17 : 0x0D)
              : SkColorSetA(SK_ColorBLACK, selected ? 0x12 : 0x0A);
}

SkColor GetFloatingUrlColor(bool dark) {
  // --rime-ntp-url in app.css.
  return dark ? SkColorSetRGB(0x8E, 0xC9, 0xDD) : SkColorSetRGB(0x2A, 0x84, 0xA4);
}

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
  TabStripModel* const tab_strip_model =
      browser_view_->browser()->GetTabStripModel();
  tab_strip_model->AddObserver(this);
  Observe(tab_strip_model->GetActiveWebContents());
  UpdateToolbarLocationBar();
}

FloatingUrlBarController::~FloatingUrlBarController() {
  destroying_ = true;
  browser_view_->browser()->GetTabStripModel()->RemoveObserver(this);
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
  // In the horizontal layout, new tabs open the new tab page unless the user
  // chose the floating bar for them, or for everything.
  const HeliumLayoutStateController* const layout =
      HeliumLayoutStateController::From(browser_view_->browser());
  if (layout && !layout->IsVerticalLayout() &&
      GetMode() != UrlBarFloatMode::kAlways &&
      !browser_view_->GetProfile()->GetPrefs()->GetBoolean(
          kFloatNewTabsInHorizontalLayoutPref)) {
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
  FloatingLocationBars()[location_bar] = this;
  // The new tab page's search box has larger text than the toolbar's bar.
  views::Textfield* const omnibox = location_bar->omnibox_view();
  docked_font_ = omnibox->GetFontList();
  omnibox->SetFontList(
      docked_font_->DeriveWithSizeDelta(kFloatingFontSizeDelta));
  // Shown again, if it was hidden over the new tab page.
  UpdateToolbarLocationBar();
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
  FloatingLocationBars().erase(location_bar);
  panel_height_ = 0;
  if (docked_font_) {
    location_bar->omnibox_view()->SetFontList(*docked_font_);
    docked_font_.reset();
  }
  reason_ = Reason::kFocus;
  toolbar->InvalidateLayout();
  if (!destroying_) {
    UpdateToolbarLocationBar();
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

  // As wide as the new tab page's box. Zen floats its bar a little above the
  // middle of the page, leaving room for the suggestions below it.
  const int width = std::max(
      0, std::min(kBoxMaxWidth, area.width() - 2 * kBoxSideMargin));
  // Taller while the suggestions are open, to sit under them.
  gfx::Rect bounds(area.x() + (area.width() - width) / 2,
                   area.y() + area.height() / 4, width,
                   std::max(kBoxHeight, panel_height_));
  // GetMargin() is negative, so this grows the bounds to fit the shadow.
  bounds.Inset(gfx::ShadowValue::GetMargin(GetBoxShadows()));
  host_->SetBoundsRect(bounds);
}

void FloatingUrlBarController::SetPanelHeight(int height) {
  if (height == panel_height_) {
    return;
  }
  panel_height_ = height;
  if (is_floating()) {
    UpdateBounds();
  }
}

void FloatingUrlBarController::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (selection.active_tab_changed() ||
      change.type() == TabStripModelChange::kReplaced) {
    Observe(tab_strip_model->GetActiveWebContents());
    UpdateToolbarLocationBar();
  }
}

void FloatingUrlBarController::DidStartNavigation(
    content::NavigationHandle* navigation_handle) {
  if (navigation_handle->IsInPrimaryMainFrame()) {
    UpdateToolbarLocationBar();
  }
}

void FloatingUrlBarController::DidFinishNavigation(
    content::NavigationHandle* navigation_handle) {
  // A navigation that didn't commit can leave the new tab page showing.
  if (navigation_handle->IsInPrimaryMainFrame()) {
    UpdateToolbarLocationBar();
  }
}

bool FloatingUrlBarController::ShouldHideToolbarLocationBar() const {
  LocationBarView* const location_bar = GetLocationBar();
  if (!location_bar || is_floating() ||
      browser_view_->browser()->GetType() !=
          BrowserWindowInterface::TYPE_NORMAL) {
    return false;
  }
  // Focused, as with Ctrl+L when the bar doesn't float, it shows in place.
  views::View* const focused =
      focus_manager_ ? focus_manager_->GetFocusedView() : nullptr;
  if (focused && location_bar->Contains(focused)) {
    return false;
  }
  content::WebContents* const contents = web_contents();
  return contents && IsNewTabPageUrl(contents->GetVisibleURL());
}

void FloatingUrlBarController::UpdateToolbarLocationBar() {
  LocationBarView* const location_bar = GetLocationBar();
  if (!location_bar || !location_bar->layer()) {
    return;
  }
  const bool hide = ShouldHideToolbarLocationBar();
  if (hide == toolbar_location_bar_hidden_) {
    return;
  }
  toolbar_location_bar_hidden_ = hide;
  // Hidden by its layer rather than SetVisible(), so the toolbar keeps its
  // layout and the buttons around the bar stay where they are.
  location_bar->layer()->SetOpacity(hide ? 0.0f : 1.0f);
  location_bar->SetCanProcessEventsWithinSubtree(!hide);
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
  // Over the new tab page, the toolbar's bar shows only while focused.
  UpdateToolbarLocationBar();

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
