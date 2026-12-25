// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/tab_switcher_view.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/tabs/tab_data.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_selection_state.h"
#include "chrome/browser/ui/tabs/tab_strip_user_gesture_details.h"
#include "chrome/browser/ui/thumbnails/thumbnail_tab_helper.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "components/split_tabs/split_tab_id.h"
#include "components/tabs/public/split_tab_data.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/aura/window.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/scoped_layer_animation_settings.h"
#include "ui/events/event.h"
#include "ui/events/event_target.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/view.h"

#if BUILDFLAG(IS_WIN)
#include "ui/events/win/system_event_state_lookup.h"
#endif

namespace rime {
namespace {

// Dia and Aside show the panel only once Ctrl has been held a moment, so a
// quick Ctrl+Tab switches without a flash.
constexpr base::TimeDelta kShowDelay = base::Milliseconds(150);
constexpr base::TimeDelta kCtrlPollInterval = base::Milliseconds(100);
// Dia's popover fade (section 7 of the Dia research).
constexpr base::TimeDelta kFadeInDuration = base::Milliseconds(140);

// At most three rows of four: the twelve most recent tabs. In tab strip order,
// the seven after the current tab and the four before it.
constexpr size_t kMaxEntries = 12;
constexpr size_t kEntriesBefore = 4;
constexpr int kMaxColumns = 4;

// The panel: Dia's radius 24 and 16 DIP of padding (RecentTabs.xaml).
constexpr int kPanelRadius = 24;
constexpr int kPanelPadding = 16;
constexpr float kPanelBlurSigma = 30.0f;
// Space kept between the panel and the edges of the page.
constexpr int kPanelMargin = 24;

// A card, with room around it for the selection ring.
constexpr int kCardWidth = 200;
constexpr int kCardHeight = 140;
constexpr int kCardRadius = 8;
constexpr int kRingWidth = 2;
constexpr int kRingGap = 2;
constexpr int kRingRoom = kRingWidth + kRingGap;
// The ring follows the card's corner, as Dia's radius-12 ring does around its
// radius-8 card.
constexpr int kRingRadius = kCardRadius + kRingRoom - kRingWidth / 2;
constexpr int kCellWidth = kCardWidth + 2 * kRingRoom;
constexpr int kCellHeight = kCardHeight + 2 * kRingRoom;
// 12 DIP between cards.
constexpr int kCellGap = 12 - 2 * kRingRoom;

// In a card: a row with the favicon and title, and the page's snapshot below.
constexpr int kTitleRowHeight = 28;
constexpr int kTitleRowInset = 8;
constexpr int kFaviconSize = 16;
constexpr int kFaviconTitleSpacing = 6;
constexpr int kSnapshotInset = 6;
constexpr int kSnapshotRadius = 4;
constexpr int kSplitGap = 4;
constexpr int kPlaceholderIconSize = 24;

// The space the snapshots fill, which is cut in two for a split.
gfx::Size GetSnapshotSize(size_t halves) {
  const int width = kCardWidth - 2 * kSnapshotInset;
  const int height = kCardHeight - kTitleRowHeight - kSnapshotInset;
  if (halves < 2) {
    return gfx::Size(width, height);
  }
  return gfx::Size((width - kSplitGap) / 2, height);
}

// The floating address bar's acrylic and shadow (floating_url_bar_controller
// .cc), so the panel sits with Rime's other floating surfaces.
SkColor GetPanelFill(bool dark) {
  return dark ? SkColorSetARGB(0xCC, 0x17, 0x17, 0x17)
              : SkColorSetARGB(0xCC, 0xF3, 0xF3, 0xF3);
}

SkColor GetPanelOutline(bool dark) {
  return dark ? SkColorSetA(SK_ColorWHITE, 0x14)
              : SkColorSetA(SK_ColorBLACK, 0x12);
}

gfx::ShadowValues GetPanelShadows() {
  return {
      gfx::ShadowValue(gfx::Vector2d(0, 12), 48,
                       SkColorSetA(SK_ColorBLACK, 0x80)),
      gfx::ShadowValue(gfx::Vector2d(0, 2), 8,
                       SkColorSetA(SK_ColorBLACK, 0x4D)),
  };
}

// Washes of the text color on the acrylic, as the floating bar's rows are.
SkColor GetCardFill(bool dark, bool hovered) {
  return dark ? SkColorSetA(SK_ColorWHITE, hovered ? 0x17 : 0x0D)
              : SkColorSetA(SK_ColorBLACK, hovered ? 0x12 : 0x0A);
}

SkColor GetSnapshotPlaceholderFill(bool dark) {
  return dark ? SkColorSetA(SK_ColorWHITE, 0x0A)
              : SkColorSetA(SK_ColorBLACK, 0x08);
}

bool IsDarkSurface(const views::View* view) {
  const ui::ColorProvider* const provider = view->GetColorProvider();
  return provider &&
         color_utils::IsDark(provider->GetColor(ui::kColorMenuBackground));
}

bool IsCtrlKey(ui::KeyboardCode key) {
  return key == ui::VKEY_CONTROL || key == ui::VKEY_LCONTROL ||
         key == ui::VKEY_RCONTROL;
}

bool IsCtrlHeld() {
#if BUILDFLAG(IS_WIN)
  return ui::win::IsCtrlPressed();
#else
  return true;
#endif
}

// Draws `image` to fill `dest`, cropped to its top and centered across.
void DrawSnapshot(gfx::Canvas* canvas,
                  const gfx::ImageSkia& image,
                  const gfx::Rect& dest) {
  if (image.isNull() || dest.IsEmpty() || image.width() <= 0 ||
      image.height() <= 0) {
    return;
  }
  const float scale =
      std::max(static_cast<float>(dest.width()) / image.width(),
               static_cast<float>(dest.height()) / image.height());
  const int src_width = std::min(
      image.width(), static_cast<int>(std::round(dest.width() / scale)));
  const int src_height = std::min(
      image.height(), static_cast<int>(std::round(dest.height() / scale)));
  const int src_x = (image.width() - src_width) / 2;
  canvas->DrawImageInt(image, src_x, 0, src_width, src_height, dest.x(),
                       dest.y(), dest.width(), dest.height(),
                       /*filter=*/true);
}

// One card: the favicon and title of each tab above its page's snapshot. A
// split's two tabs share a card, side by side.
class SwitcherCard : public views::Button {
  METADATA_HEADER(SwitcherCard, views::Button)

 public:
  SwitcherCard(TabSwitcherController* controller, size_t index)
      : views::Button(base::BindRepeating(&TabSwitcherController::OnCardPressed,
                                          base::Unretained(controller),
                                          index)),
        controller_(controller),
        index_(index) {
    SetFocusBehavior(FocusBehavior::NEVER);
    const size_t halves = GetEntry().tabs.size();
    for (size_t i = 0; i < halves; ++i) {
      Half half;
      half.icon = AddChildView(std::make_unique<views::ImageView>());
      half.icon->SetImageSize(gfx::Size(kFaviconSize, kFaviconSize));
      half.icon->SetCanProcessEventsWithinSubtree(false);
      half.title = AddChildView(std::make_unique<views::Label>());
      half.title->SetFontList(half.title->font_list().DeriveWithSizeDelta(1));
      half.title->SetHorizontalAlignment(gfx::ALIGN_LEFT);
      half.title->SetElideBehavior(gfx::FADE_TAIL);
      half.title->SetAutoColorReadabilityEnabled(false);
      half.title->SetBackgroundColor(SK_ColorTRANSPARENT);
      half.title->SetCanProcessEventsWithinSubtree(false);
      halves_.push_back(half);
    }
    Refresh();
  }
  SwitcherCard(const SwitcherCard&) = delete;
  SwitcherCard& operator=(const SwitcherCard&) = delete;
  ~SwitcherCard() override = default;

  const TabSwitcherEntry& GetEntry() const {
    return *controller_->entries()[index_];
  }

  bool HasTab(const tabs::TabInterface* tab) const {
    for (const tabs::TabHandle& handle : GetEntry().tabs) {
      if (handle.Get() == tab) {
        return true;
      }
    }
    return false;
  }

  void SetSelected(bool selected) {
    if (selected_ == selected) {
      return;
    }
    selected_ = selected;
    SchedulePaint();
  }

  // Takes the tabs' current titles and favicons.
  void Refresh() {
    const TabSwitcherEntry& entry = GetEntry();
    std::u16string name;
    for (size_t i = 0; i < halves_.size() && i < entry.tabs.size(); ++i) {
      tabs::TabInterface* const tab = entry.tabs[i].Get();
      if (!tab) {
        continue;
      }
      const tabs::TabData data = tabs::TabData::FromTabInterface(tab);
      halves_[i].favicon = data.favicon;
      halves_[i].icon->SetImage(data.favicon);
      halves_[i].title->SetText(data.title);
      if (!name.empty()) {
        name += u", ";
      }
      name += data.title;
    }
    if (!name.empty()) {
      GetViewAccessibility().SetName(name);
    }
    SchedulePaint();
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(kCellWidth, kCellHeight);
  }

  void Layout(PassKey) override {
    const gfx::Rect card = GetCardBounds();
    for (size_t i = 0; i < halves_.size(); ++i) {
      const gfx::Rect snapshot = GetSnapshotBounds(i);
      // The title row spans its half of the card, above its snapshot.
      const int left = halves_.size() < 2 ? card.x() : snapshot.x();
      const int right = halves_.size() < 2 ? card.right() : snapshot.right();
      const int x =
          left + (halves_.size() < 2 ? kTitleRowInset
                                     : kTitleRowInset - kSnapshotInset);
      const int row_y = card.y();
      halves_[i].icon->SetBounds(
          x, row_y + (kTitleRowHeight - kFaviconSize) / 2, kFaviconSize,
          kFaviconSize);
      const int title_x = x + kFaviconSize + kFaviconTitleSpacing;
      const int title_right =
          right - (halves_.size() < 2 ? kTitleRowInset : 0);
      halves_[i].title->SetBounds(title_x, row_y,
                                  std::max(0, title_right - title_x),
                                  kTitleRowHeight);
    }
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    const SkColor text =
        GetColorProvider()->GetColor(ui::kColorMenuItemForeground);
    for (Half& half : halves_) {
      half.title->SetEnabledColor(text);
    }
    SchedulePaint();
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const bool dark = IsDarkSurface(this);
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(GetCardFill(dark, hovered));
    canvas->DrawRoundRect(gfx::RectF(GetCardBounds()), kCardRadius, flags);

    const TabSwitcherEntry& entry = GetEntry();
    for (size_t i = 0; i < halves_.size(); ++i) {
      const gfx::Rect snapshot = GetSnapshotBounds(i);
      gfx::ScopedCanvas scoped_canvas(canvas);
      canvas->sk_canvas()->clipRRect(
          SkRRect::MakeRectXY(gfx::RectToSkRect(snapshot), kSnapshotRadius,
                              kSnapshotRadius),
          /*do_anti_alias=*/true);
      if (i < entry.thumbnails.size() && !entry.thumbnails[i].isNull()) {
        DrawSnapshot(canvas, entry.thumbnails[i], snapshot);
        continue;
      }
      // No snapshot yet: the favicon, larger, on a faint fill.
      cc::PaintFlags placeholder;
      placeholder.setColor(GetSnapshotPlaceholderFill(dark));
      canvas->DrawRect(gfx::RectF(snapshot), placeholder);
      const gfx::ImageSkia icon =
          halves_[i].favicon.Rasterize(GetColorProvider());
      if (!icon.isNull() && icon.width() > 0 && icon.height() > 0) {
        const gfx::Rect icon_bounds(
            snapshot.x() + (snapshot.width() - kPlaceholderIconSize) / 2,
            snapshot.y() + (snapshot.height() - kPlaceholderIconSize) / 2,
            kPlaceholderIconSize, kPlaceholderIconSize);
        canvas->DrawImageInt(icon, 0, 0, icon.width(), icon.height(),
                             icon_bounds.x(), icon_bounds.y(),
                             icon_bounds.width(), icon_bounds.height(),
                             /*filter=*/true);
      }
    }

    if (selected_) {
      // Rime's teal, through the color pipeline (kColorRefPrimary40 and 80).
      cc::PaintFlags ring;
      ring.setAntiAlias(true);
      ring.setStyle(cc::PaintFlags::kStroke_Style);
      ring.setStrokeWidth(kRingWidth);
      ring.setColor(GetColorProvider()->GetColor(ui::kColorSysPrimary));
      gfx::RectF ring_bounds(GetLocalBounds());
      ring_bounds.Inset(kRingWidth / 2.0f);
      canvas->DrawRoundRect(ring_bounds, kRingRadius, ring);
    }
  }

  // views::Button:
  void StateChanged(ButtonState old_state) override {
    views::Button::StateChanged(old_state);
    SchedulePaint();
  }

 private:
  struct Half {
    raw_ptr<views::ImageView> icon = nullptr;
    raw_ptr<views::Label> title = nullptr;
    ui::ImageModel favicon;
  };

  gfx::Rect GetCardBounds() const {
    gfx::Rect card = GetLocalBounds();
    card.Inset(kRingRoom);
    return card;
  }

  gfx::Rect GetSnapshotBounds(size_t half) const {
    const gfx::Rect card = GetCardBounds();
    const gfx::Size size = GetSnapshotSize(halves_.size());
    const int x = card.x() + kSnapshotInset +
                  static_cast<int>(half) * (size.width() + kSplitGap);
    return gfx::Rect(x, card.y() + kTitleRowHeight, size.width(),
                     size.height());
  }

  const raw_ptr<TabSwitcherController> controller_;
  const size_t index_;
  std::vector<Half> halves_;
  bool selected_ = false;
};

BEGIN_METADATA(SwitcherCard)
END_METADATA

// The acrylic panel holding the cards: the page blurred under a tint, on a
// layer of its own so its corners can be clipped.
class SwitcherPanel : public views::View {
  METADATA_HEADER(SwitcherPanel, views::View)

 public:
  SwitcherPanel() {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    layer()->SetBackgroundBlur(kPanelBlurSigma);
    layer()->SetRoundedCornerRadius(gfx::RoundedCornersF(kPanelRadius));
    layer()->SetIsFastRoundedCorner(true);
  }
  SwitcherPanel(const SwitcherPanel&) = delete;
  SwitcherPanel& operator=(const SwitcherPanel&) = delete;
  ~SwitcherPanel() override = default;

  void set_columns(int columns) { columns_ = std::max(1, columns); }
  int columns() const { return columns_; }

  // views::View:
  void Layout(PassKey) override {
    const int inset = kPanelPadding - kRingRoom;
    int i = 0;
    for (views::View* card : children()) {
      const int column = i % columns_;
      const int row = i / columns_;
      card->SetBounds(inset + column * (kCellWidth + kCellGap),
                      inset + row * (kCellHeight + kCellGap), kCellWidth,
                      kCellHeight);
      ++i;
    }
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const bool dark = IsDarkSurface(this);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(GetPanelFill(dark));
    canvas->DrawRoundRect(gfx::RectF(GetLocalBounds()), kPanelRadius, flags);
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1);
    flags.setColor(GetPanelOutline(dark));
    gfx::RectF outline(GetLocalBounds());
    outline.Inset(0.5f);
    canvas->DrawRoundRect(outline, kPanelRadius - 0.5f, flags);
  }

  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    SchedulePaint();
  }

 private:
  int columns_ = kMaxColumns;
};

BEGIN_METADATA(SwitcherPanel)
END_METADATA

}  // namespace

// Holds the panel, with room around it for its shadow, on a layer that fades
// in.
class TabSwitcherView : public views::View {
  METADATA_HEADER(TabSwitcherView, views::View)

 public:
  explicit TabSwitcherView(TabSwitcherController* controller)
      : controller_(controller) {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    panel_ = AddChildView(std::make_unique<SwitcherPanel>());
    GetViewAccessibility().SetRole(ax::mojom::Role::kGroup);
    GetViewAccessibility().SetName(u"Tabs");
    Rebuild();
  }
  TabSwitcherView(const TabSwitcherView&) = delete;
  TabSwitcherView& operator=(const TabSwitcherView&) = delete;
  ~TabSwitcherView() override = default;

  // Recreates the cards from the controller's entries.
  void Rebuild() {
    panel_->RemoveAllChildViews();
    cards_.clear();
    const size_t count = controller_->entries().size();
    for (size_t i = 0; i < count; ++i) {
      cards_.push_back(panel_->AddChildView(
          std::make_unique<SwitcherCard>(controller_, i)));
    }
    SetSelected(controller_->selected());
    panel_->InvalidateLayout();
  }

  void SetSelected(size_t index) {
    for (size_t i = 0; i < cards_.size(); ++i) {
      cards_[i]->SetSelected(i == index);
    }
  }

  void OnThumbnailChanged(const TabSwitcherEntry* entry) {
    for (SwitcherCard* card : cards_) {
      if (&card->GetEntry() == entry) {
        card->SchedulePaint();
      }
    }
  }

  void RefreshTab(const tabs::TabInterface* tab) {
    for (SwitcherCard* card : cards_) {
      if (card->HasTab(tab)) {
        card->Refresh();
      }
    }
  }

  int columns() const { return panel_->columns(); }

  // The size of the view, shadow included, with the most columns that fit in
  // `max_width`.
  gfx::Size SizeForWidth(int max_width) {
    const int count = static_cast<int>(cards_.size());
    const int padding = 2 * (kPanelPadding - kRingRoom);
    const int fit = (max_width - padding + kCellGap) / (kCellWidth + kCellGap);
    const int columns = std::clamp(std::min(fit, kMaxColumns), 1,
                                   std::max(1, count));
    panel_->set_columns(columns);
    const int rows = std::max(1, (count + columns - 1) / columns);
    gfx::Rect bounds(
        gfx::Size(padding + columns * kCellWidth + (columns - 1) * kCellGap,
                  padding + rows * kCellHeight + (rows - 1) * kCellGap));
    // GetMargin() is negative, so this grows the bounds to fit the shadow.
    bounds.Inset(gfx::ShadowValue::GetMargin(GetPanelShadows()));
    return bounds.size();
  }

  // The panel's bounds in this view: all of it but the room for the shadow.
  gfx::Rect GetPanelBounds() const {
    gfx::Rect panel = GetLocalBounds();
    panel.Inset(-gfx::ShadowValue::GetMargin(GetPanelShadows()));
    return panel;
  }

  void FadeIn() {
    if (!gfx::Animation::ShouldRenderRichAnimation()) {
      return;
    }
    layer()->SetOpacity(0.0f);
    ui::ScopedLayerAnimationSettings settings(layer()->GetAnimator());
    settings.SetTransitionDuration(kFadeInDuration);
    settings.SetTweenType(gfx::Tween::EASE_OUT);
    layer()->SetOpacity(1.0f);
  }

  // views::View:
  void Layout(PassKey) override {
    panel_->SetBoundsRect(GetPanelBounds());
  }

  void OnPaint(gfx::Canvas* canvas) override {
    // Only the shadow: the panel paints itself.
    const gfx::Rect panel = GetPanelBounds();
    gfx::ScopedCanvas scoped_canvas(canvas);
    canvas->sk_canvas()->clipRRect(
        SkRRect::MakeRectXY(gfx::RectToSkRect(panel), kPanelRadius,
                            kPanelRadius),
        SkClipOp::kDifference, /*do_anti_alias=*/true);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(SK_ColorBLACK);
    flags.setLooper(gfx::CreateShadowDrawLooper(GetPanelShadows()));
    canvas->DrawRoundRect(gfx::RectF(panel), kPanelRadius, flags);
  }

 private:
  const raw_ptr<TabSwitcherController> controller_;
  raw_ptr<SwitcherPanel> panel_ = nullptr;
  std::vector<raw_ptr<SwitcherCard>> cards_;
};

BEGIN_METADATA(TabSwitcherView)
END_METADATA

TabSwitcherEntry::TabSwitcherEntry() = default;
TabSwitcherEntry::~TabSwitcherEntry() = default;

TabSwitcherController::TabSwitcherController(BrowserView* browser_view)
    : browser_view_(browser_view) {}

TabSwitcherController::~TabSwitcherController() {
  Close();
}

bool TabSwitcherController::IsEnabled() const {
  BrowserWindowInterface* const browser = browser_view_->browser();
  if (!browser ||
      browser->GetType() != BrowserWindowInterface::TYPE_NORMAL) {
    return false;
  }
  return browser_view_->GetProfile()->GetPrefs()->GetBoolean(
      prefs::kTabSwitcherEnabled);
}

bool TabSwitcherController::HandleCycleCommand(bool forward) {
  // Ctrl+Tab while the switcher is open, if the key reached the accelerator
  // rather than this controller's own handler.
  if (active_) {
    Move(forward ? 1 : -1);
    return true;
  }
  if (!IsEnabled() || !IsCtrlHeld()) {
    return false;
  }
  views::Widget* const widget = browser_view_->GetWidget();
  if (!widget || !widget->GetNativeWindow()) {
    return false;
  }
  BuildEntries();
  if (entries_.size() < 2) {
    entries_.clear();
    return false;
  }

  active_ = true;
  selected_ = forward ? 1 : entries_.size() - 1;

  // The key presses that follow, and Ctrl's release, reach the page or the
  // browser's views through this window. Seeing them before either does keeps
  // Tab and the arrows from moving focus in the page meanwhile.
  event_window_ = widget->GetNativeWindow();
  event_window_->AddPreTargetHandler(this, ui::EventTarget::Priority::kSystem);
  widget_observation_.Observe(widget);
  browser_view_->browser()->GetTabStripModel()->AddObserver(this);

  // Start decoding snapshots now, so they're ready when the panel shows.
  for (const std::unique_ptr<TabSwitcherEntry>& entry : entries_) {
    SubscribeToThumbnails(entry.get());
  }

  show_timer_.Start(FROM_HERE, kShowDelay, this,
                    &TabSwitcherController::ShowPanel);
  ctrl_poll_timer_.Start(FROM_HERE, kCtrlPollInterval, this,
                         &TabSwitcherController::CheckCtrl);
  return true;
}

void TabSwitcherController::BuildEntries() {
  entries_.clear();
  TabStripModel* const model = browser_view_->browser()->GetTabStripModel();
  tabs::TabInterface* const active = model->GetActiveTab();
  if (!active) {
    return;
  }

  // The order Ctrl+Tab cycles in (TabStripModel::SelectRelativeTabCycle).
  const bool mru =
      browser_view_->GetProfile()->GetPrefs()->GetBoolean(
          ::prefs::kTabCyclingMRU);
  std::vector<tabs::TabInterface*> order;
  order.push_back(active);
  if (mru) {
    std::vector<tabs::TabInterface*> others;
    for (tabs::TabInterface* tab : *model) {
      if (tab != active) {
        others.push_back(tab);
      }
    }
    std::stable_sort(others.begin(), others.end(),
                     [](tabs::TabInterface* a, tabs::TabInterface* b) {
                       return a->GetContents()->GetLastActiveTimeTicks() >
                              b->GetContents()->GetLastActiveTimeTicks();
                     });
    order.insert(order.end(), others.begin(), others.end());
  } else {
    // As TabStripModel::SelectRelativeTab: past collapsed groups, and within
    // the focused group when there is one.
    const int count = model->count();
    const int start = model->active_index();
    const std::optional<tab_groups::TabGroupId> focused_group =
        model->GetFocusedGroup();
    for (int i = 1; i < count; ++i) {
      const int index = (start + i) % count;
      if (model->IsTabCollapsed(index)) {
        continue;
      }
      tabs::TabInterface* const tab = model->GetTabAtIndex(index);
      if (!tab ||
          (focused_group.has_value() &&
           !tabs::TabStripModelSelectionState::IsTabValidInFocusedGroup(
               tab, focused_group))) {
        continue;
      }
      order.push_back(tab);
    }
  }

  // A split is one card, where its first tab in the order would be.
  std::vector<split_tabs::SplitTabId> seen_splits;
  for (tabs::TabInterface* tab : order) {
    auto entry = std::make_unique<TabSwitcherEntry>();
    entry->target = tab->GetHandle();
    if (const std::optional<split_tabs::SplitTabId> split = tab->GetSplit()) {
      if (std::find(seen_splits.begin(), seen_splits.end(), *split) !=
          seen_splits.end()) {
        continue;
      }
      seen_splits.push_back(*split);
      if (split_tabs::SplitTabData* data = model->GetSplitData(*split)) {
        for (tabs::TabInterface* split_tab : data->ListTabs()) {
          entry->tabs.push_back(split_tab->GetHandle());
        }
      }
    }
    if (entry->tabs.empty()) {
      entry->tabs.push_back(tab->GetHandle());
    }
    entry->thumbnails.resize(entry->tabs.size());
    entries_.push_back(std::move(entry));
  }

  if (entries_.size() > kMaxEntries) {
    if (mru) {
      entries_.erase(entries_.begin() + kMaxEntries, entries_.end());
    } else {
      entries_.erase(entries_.begin() + (kMaxEntries - kEntriesBefore),
                     entries_.end() - kEntriesBefore);
    }
  }
}

void TabSwitcherController::SubscribeToThumbnails(TabSwitcherEntry* entry) {
  const gfx::Size size_hint = GetSnapshotSize(entry->tabs.size());
  for (size_t i = 0; i < entry->tabs.size(); ++i) {
    tabs::TabInterface* const tab = entry->tabs[i].Get();
    ThumbnailTabHelper* const helper =
        tab ? ThumbnailTabHelper::From(tab) : nullptr;
    scoped_refptr<ThumbnailImage> thumbnail =
        helper ? helper->thumbnail() : nullptr;
    if (!thumbnail) {
      continue;
    }
    std::unique_ptr<ThumbnailImage::Subscription> subscription =
        thumbnail->Subscribe();
    subscription->SetSizeHint(size_hint);
    // The entry owns the subscription, so neither pointer outlives it.
    subscription->SetUncompressedImageCallback(base::BindRepeating(
        &TabSwitcherController::OnThumbnail, base::Unretained(this),
        base::Unretained(entry), i));
    entry->subscriptions.push_back(std::move(subscription));
    thumbnail->RequestThumbnailImage();
  }
}

void TabSwitcherController::OnThumbnail(TabSwitcherEntry* entry,
                                        size_t half,
                                        gfx::ImageSkia image) {
  if (half >= entry->thumbnails.size()) {
    return;
  }
  entry->thumbnails[half] = std::move(image);
  if (panel_) {
    panel_->OnThumbnailChanged(entry);
  }
}

void TabSwitcherController::Move(int delta) {
  const int count = static_cast<int>(entries_.size());
  if (count == 0) {
    return;
  }
  selected_ = static_cast<size_t>(
      ((static_cast<int>(selected_) + delta) % count + count) % count);
  if (panel_) {
    panel_->SetSelected(selected_);
  }
}

void TabSwitcherController::MoveRows(int delta) {
  const int columns = panel_ ? panel_->columns() : kMaxColumns;
  const int target = static_cast<int>(selected_) + delta * columns;
  if (target < 0 || target >= static_cast<int>(entries_.size())) {
    return;
  }
  selected_ = static_cast<size_t>(target);
  if (panel_) {
    panel_->SetSelected(selected_);
  }
}

void TabSwitcherController::ShowPanel() {
  if (!active_ || panel_) {
    return;
  }
  // Ctrl went up without this controller seeing it.
  if (!IsCtrlHeld()) {
    Commit();
    return;
  }
  panel_ =
      browser_view_->AddChildView(std::make_unique<TabSwitcherView>(this));
  UpdatePanelBounds();
  panel_->FadeIn();
}

void TabSwitcherController::UpdatePanelBounds() {
  if (!panel_) {
    return;
  }
  // Centered over the page.
  gfx::Rect area = browser_view_->GetLocalBounds();
  if (views::View* const contents = browser_view_->contents_container();
      contents && contents->parent() && !contents->bounds().IsEmpty()) {
    area = views::View::ConvertRectToTarget(contents->parent(), browser_view_,
                                            contents->bounds());
  }
  const gfx::Size size =
      panel_->SizeForWidth(area.width() - 2 * kPanelMargin);
  panel_->SetBounds(area.x() + (area.width() - size.width()) / 2,
                    area.y() + (area.height() - size.height()) / 2,
                    size.width(), size.height());
  panel_->InvalidateLayout();
}

void TabSwitcherController::CheckCtrl() {
  if (active_ && !IsCtrlHeld()) {
    Commit();
  }
}

void TabSwitcherController::OnCardPressed(size_t index) {
  // The card goes away with the panel, so not while it handles the click.
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<TabSwitcherController> controller,
                        size_t index) {
                       if (!controller || !controller->active_ ||
                           index >= controller->entries_.size()) {
                         return;
                       }
                       controller->selected_ = index;
                       controller->Commit();
                     },
                     weak_ptr_factory_.GetWeakPtr(), index));
}

void TabSwitcherController::Commit() {
  if (!active_) {
    return;
  }
  const tabs::TabHandle target = selected_ < entries_.size()
                                     ? entries_[selected_]->target
                                     : tabs::TabHandle();
  Close();
  tabs::TabInterface* const tab = target.Get();
  if (!tab) {
    return;
  }
  TabStripModel* const model = browser_view_->browser()->GetTabStripModel();
  if (model->GetIndexOfTab(tab) == TabStripModel::kNoTab ||
      model->GetActiveTab() == tab) {
    return;
  }
  model->ActivateTab(
      tab, TabStripUserGestureDetails(
               TabStripUserGestureDetails::GestureType::kKeyboard));
}

void TabSwitcherController::Close() {
  if (!active_) {
    return;
  }
  active_ = false;
  show_timer_.Stop();
  ctrl_poll_timer_.Stop();
  if (event_window_) {
    event_window_->RemovePreTargetHandler(this);
    event_window_ = nullptr;
  }
  widget_observation_.Reset();
  if (BrowserWindowInterface* const browser = browser_view_->browser()) {
    browser->GetTabStripModel()->RemoveObserver(this);
  }
  if (panel_) {
    TabSwitcherView* const panel = panel_;
    panel_ = nullptr;
    browser_view_->RemoveChildViewT(panel);
  }
  entries_.clear();
  selected_ = 0;
}

void TabSwitcherController::OnKeyEvent(ui::KeyEvent* event) {
  if (!active_) {
    return;
  }
  const ui::KeyboardCode key = event->key_code();
  if (event->type() == ui::EventType::kKeyReleased) {
    if (IsCtrlKey(key)) {
      // Let the page see Ctrl go up too.
      Commit();
      return;
    }
    // The releases of the keys the switcher used.
    if (key == ui::VKEY_TAB || key == ui::VKEY_LEFT || key == ui::VKEY_RIGHT ||
        key == ui::VKEY_UP || key == ui::VKEY_DOWN) {
      event->StopPropagation();
    }
    return;
  }
  if (event->type() != ui::EventType::kKeyPressed) {
    return;
  }

  switch (key) {
    case ui::VKEY_TAB:
      Move(event->IsShiftDown() ? -1 : 1);
      break;
    case ui::VKEY_RIGHT:
      Move(1);
      break;
    case ui::VKEY_LEFT:
      Move(-1);
      break;
    case ui::VKEY_DOWN:
      MoveRows(1);
      break;
    case ui::VKEY_UP:
      MoveRows(-1);
      break;
    case ui::VKEY_RETURN:
      Commit();
      break;
    case ui::VKEY_ESCAPE:
      Close();
      break;
    case ui::VKEY_CONTROL:
    case ui::VKEY_LCONTROL:
    case ui::VKEY_RCONTROL:
    case ui::VKEY_SHIFT:
    case ui::VKEY_LSHIFT:
    case ui::VKEY_RSHIFT:
      // Modifiers, and Ctrl's own repeats, pass through.
      return;
    default:
      // Any other shortcut does what it always does: before the panel shows,
      // after the switch Ctrl+Tab already meant; once it shows, instead of
      // switching.
      if (panel_) {
        Close();
      } else {
        Commit();
      }
      return;
  }
  event->StopPropagation();
}

void TabSwitcherController::OnMouseEvent(ui::MouseEvent* event) {
  if (!active_ || event->type() != ui::EventType::kMousePressed) {
    return;
  }
  if (panel_) {
    gfx::Point point = event->root_location();
    views::View::ConvertPointFromWidget(panel_, &point);
    if (panel_->HitTestPoint(point)) {
      // A card handles it.
      return;
    }
  }
  // A click anywhere else closes the switcher; don't remove this handler
  // while it dispatches the event.
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<TabSwitcherController> controller) {
                       if (controller) {
                         controller->Close();
                       }
                     },
                     weak_ptr_factory_.GetWeakPtr()));
}

void TabSwitcherController::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (!active_) {
    return;
  }
  // Something else switched tabs.
  if (selection.active_tab_changed()) {
    Close();
    return;
  }
  if (change.type() == TabStripModelChange::kSelectionOnly) {
    return;
  }

  // Tabs came or went: start over, keeping the highlight on the same tab.
  const tabs::TabHandle highlighted = selected_ < entries_.size()
                                          ? entries_[selected_]->target
                                          : tabs::TabHandle();
  // The cards point into the entries, so they go first.
  if (panel_) {
    TabSwitcherView* const panel = panel_;
    panel_ = nullptr;
    browser_view_->RemoveChildViewT(panel);
  }
  BuildEntries();
  if (entries_.size() < 2) {
    Close();
    return;
  }
  selected_ = 1;
  for (size_t i = 0; i < entries_.size(); ++i) {
    for (const tabs::TabHandle& handle : entries_[i]->tabs) {
      if (handle == highlighted) {
        selected_ = i;
      }
    }
  }
  for (const std::unique_ptr<TabSwitcherEntry>& entry : entries_) {
    SubscribeToThumbnails(entry.get());
  }
  if (!show_timer_.IsRunning()) {
    panel_ =
        browser_view_->AddChildView(std::make_unique<TabSwitcherView>(this));
    UpdatePanelBounds();
  }
}

void TabSwitcherController::OnTabChangedAt(tabs::TabInterface* tab,
                                           TabChangeType change_type) {
  if (panel_ && change_type == TabChangeType::kAll) {
    panel_->RefreshTab(tab);
  }
}

void TabSwitcherController::OnWidgetActivationChanged(views::Widget* widget,
                                                      bool active) {
  if (active || !active_) {
    return;
  }
  // Another window took the keyboard, so Ctrl's release won't arrive. Once
  // the panel is up, that cancels; before, the quick switch still happens.
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<TabSwitcherController> controller) {
                       if (!controller) {
                         return;
                       }
                       if (controller->panel_) {
                         controller->Close();
                       } else {
                         controller->Commit();
                       }
                     },
                     weak_ptr_factory_.GetWeakPtr()));
}

void TabSwitcherController::OnWidgetDestroying(views::Widget* widget) {
  Close();
}

}  // namespace rime
