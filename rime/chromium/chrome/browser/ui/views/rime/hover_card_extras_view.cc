// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/hover_card_extras_view.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "build/build_config.h"
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/tabs/tab_data.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/chrome_typography.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/rime/aside_icons.h"
#include "chrome/browser/ui/views/rime/rime_design.h"
#include "chrome/browser/ui/views/tabs/hovercard/hover_card_anchor_target.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/split_tab_data.h"
#include "components/url_formatter/url_formatter.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/flex_layout.h"
#include "ui/views/layout/flex_layout_types.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"

#if BUILDFLAG(IS_WIN)
#include <windows.h>

#include "ui/base/win/internal_constants.h"
#include "ui/views/win/hwnd_util.h"
#endif

namespace rime {

namespace {

// Chromium's card: text 12 DIPs from its edges, and 4 DIPs between the title
// and the domain.
constexpr int kTextInset = 12;
constexpr int kTitleDomainSpacing = 4;
// Space between the halves of a split.
constexpr int kHalfSpacing = 8;

// The buttons: 24 DIP squares with 16 DIP icons. Their squares reach this far
// past the icons, into the card's margins, so the icons line up with the
// text's edges.
constexpr int kActionButtonSize = 24;
constexpr int kActionIconSize = 16;
constexpr int kActionOverhang = (kActionButtonSize - kActionIconSize) / 2;
constexpr int kActionButtonCornerRadius = kRadiusControl;
constexpr int kActionButtonSpacing = 0;
// The space between the title and the first icon.
constexpr int kTitleActionsGap = 8;
// The title's first line is 20 DIPs tall; the buttons are centered on it, so
// they start this far above it.
constexpr int kTitleLineHeight = 20;
constexpr int kTitleNudge = (kActionButtonSize - kTitleLineHeight) / 2;
// The same faint wash as the tab row's buttons (8%), a little stronger
// pressed (14%). At rest the icon is dimmed to 73%, as the New Tab plus is
// when hovered.
constexpr SkAlpha kActionHoverAlpha = kHoverAlpha;
constexpr SkAlpha kActionPressedAlpha = kPressedAlpha;
constexpr int kActionIconOpacityPercent = 73;

std::u16string FormatDomain(const tabs::TabData& data) {
  const GURL& url = data.last_committed_url.is_valid() ? data.last_committed_url
                                                       : data.visible_url;
  if (!data.should_display_url || !url.is_valid()) {
    return std::u16string();
  }
  return url_formatter::FormatUrl(
      url,
      url_formatter::kFormatUrlOmitDefaults |
          url_formatter::kFormatUrlOmitHTTPS |
          url_formatter::kFormatUrlOmitTrivialSubdomains |
          url_formatter::kFormatUrlTrimAfterHost |
          url_formatter::kFormatReplaceChromeProtocol,
      base::UnescapeRule::NORMAL, nullptr, nullptr, nullptr);
}

GURL GetBookmarkUrl(const tabs::TabData& data) {
  return data.last_committed_url.is_valid() ? data.last_committed_url
                                            : data.visible_url;
}

bookmarks::BookmarkModel* GetBookmarkModel(tabs::TabInterface* tab) {
  if (!tab || !tab->GetBrowserWindowInterface()) {
    return nullptr;
  }
  Profile* profile = tab->GetBrowserWindowInterface()->GetProfile();
  bookmarks::BookmarkModel* model =
      profile ? BookmarkModelFactory::GetForBrowserContext(profile) : nullptr;
  return model && model->loaded() ? model : nullptr;
}

}  // namespace

// A 28 DIP icon button with the tab row's hover wash. The icon is outline;
// an "on" state shows only in the accent color.
class HoverCardActionButton : public views::Button {
  METADATA_HEADER(HoverCardActionButton, views::Button)

 public:
  HoverCardActionButton(PressedCallback callback,
                        const gfx::VectorIcon& icon,
                        int icon_size)
      : views::Button(std::move(callback)),
        icon_(&icon),
        icon_size_(icon_size) {
    // Clicking the card must not take focus from the page.
    SetFocusBehavior(FocusBehavior::NEVER);
    SetInstallFocusRingOnFocus(false);
  }

  void SetIcon(const gfx::VectorIcon& icon) {
    if (icon_ == &icon) {
      return;
    }
    icon_ = &icon;
    SchedulePaint();
  }

  void SetOn(bool on) {
    if (on_ == on) {
      return;
    }
    on_ = on;
    SchedulePaint();
  }

  void SetLabel(const std::u16string& label) {
    SetTooltipText(label);
    GetViewAccessibility().SetName(label);
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(kActionButtonSize, kActionButtonSize);
  }

  void OnPaintBackground(gfx::Canvas* canvas) override {
    const ButtonState state = GetState();
    if (state != STATE_HOVERED && state != STATE_PRESSED) {
      return;
    }
    const SkColor foreground =
        GetColorProvider()->GetColor(kColorTabHoverCardForeground);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(SkColorSetA(foreground, state == STATE_PRESSED
                                               ? kActionPressedAlpha
                                               : kActionHoverAlpha));
    canvas->DrawRoundRect(gfx::RectF(GetLocalBounds()),
                          kActionButtonCornerRadius, flags);
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* colors = GetColorProvider();
    SkColor color;
    if (on_) {
      color = colors->GetColor(ui::kColorSysPrimary);
    } else {
      color = colors->GetColor(kColorTabHoverCardForeground);
      if (GetState() == STATE_NORMAL) {
        color = SkColorSetA(
            color, SkColorGetA(color) * kActionIconOpacityPercent / 100);
      }
    }
    gfx::ScopedCanvas scoped(canvas);
    canvas->Translate(
        gfx::Vector2d((width() - icon_size_) / 2, (height() - icon_size_) / 2));
    gfx::PaintVectorIcon(canvas, *icon_, icon_size_, color);
  }

  // views::Button:
  void StateChanged(ButtonState old_state) override {
    views::Button::StateChanged(old_state);
    SchedulePaint();
  }

 private:
  raw_ptr<const gfx::VectorIcon> icon_;
  const int icon_size_;
  bool on_ = false;
};

BEGIN_METADATA(HoverCardActionButton)
END_METADATA

void AllowHoverCardClicks(views::Widget* widget) {
#if BUILDFLAG(IS_WIN)
  // The window's own message handler removes the property as it goes.
  if (HWND hwnd = widget ? views::HWNDForWidget(widget) : nullptr) {
    ::SetProp(hwnd, ui::kRimeClickWithoutActivation,
              reinterpret_cast<HANDLE>(1));
  }
#endif
}

views::View* SetUpHoverCardTitleRow(views::View* row, views::View* title) {
  row->SetLayoutManager(std::make_unique<views::FlexLayout>())
      ->SetOrientation(views::LayoutOrientation::kHorizontal)
      .SetCrossAxisAlignment(views::LayoutAlignment::kStart);
  title->SetProperty(
      views::kFlexBehaviorKey,
      views::FlexSpecification(views::LayoutOrientation::kHorizontal,
                               views::MinimumFlexSizeRule::kScaleToZero,
                               views::MaximumFlexSizeRule::kUnbounded,
                               /*adjust_height_for_width=*/true));
  // The title keeps 12 DIPs from the card's edge when there are no buttons.
  title->SetProperty(views::kMarginsKey,
                     gfx::Insets::TLBR(kTitleNudge, 0, 0, kActionOverhang));
  views::View* slot = row->AddChildView(std::make_unique<views::View>());
  // A box layout, which takes no room for buttons that are hidden.
  slot->SetLayoutManager(std::make_unique<views::BoxLayout>());
  slot->SetProperty(
      views::kMarginsKey,
      gfx::Insets::TLBR(0, kTitleActionsGap - 2 * kActionOverhang, 0, 0));
  return slot;
}

gfx::Insets GetHoverCardTitleRowMargins(bool has_domain) {
  return gfx::Insets::TLBR(kTextInset - kTitleNudge, kTextInset,
                           has_domain ? 0 : kTextInset - kTitleNudge,
                           kTextInset - kActionOverhang);
}

tabs::TabInterface* FindTabForHoverCardTarget(
    TabStripRegionView* tab_strip,
    BrowserWindowInterface* browser,
    const HoverCardAnchorTarget* target) {
  if (!tab_strip || !browser || !target || !browser->GetTabStripModel()) {
    return nullptr;
  }
  const views::View* view = target->GetView();
  TabStripModel* model = browser->GetTabStripModel();
  for (int i = 0; i < model->count(); ++i) {
    tabs::TabInterface* tab = model->GetTabAtIndex(i);
    if (tab && tab_strip->GetTabAnchorView(tab->GetHandle()) == view) {
      return tab;
    }
  }
  return nullptr;
}

bool AreHoverCardActionsEnabled(BrowserWindowInterface* browser) {
  if (!browser || browser->GetType() != BrowserWindowInterface::TYPE_NORMAL ||
      !browser->GetProfile()) {
    return false;
  }
  const PrefService::Preference* pref =
      browser->GetProfile()->GetPrefs()->FindPreference(
          prefs::kHoverCardActions);
  return pref && pref->GetValue()->is_bool() && pref->GetValue()->GetBool();
}

gfx::Rect GetHoverCardAvailableBounds(views::BubbleDialogDelegate* bubble,
                                      const gfx::Rect& anchor_rect) {
  display::Screen* screen = display::Screen::Get();
  if (!screen) {
    return gfx::Rect();
  }
  gfx::Rect bounds =
      screen->GetDisplayNearestPoint(anchor_rect.CenterPoint()).work_area();
  if (views::Widget* anchor = bubble ? bubble->anchor_widget() : nullptr) {
    if (views::Widget* window = anchor->GetTopLevelWidget()) {
      gfx::Rect window_bounds = window->GetWindowBoundsInScreen();
      window_bounds.Intersect(bounds);
      if (!window_bounds.IsEmpty()) {
        bounds = window_bounds;
      }
    }
  }
  return bounds;
}

HoverCardExtrasView::HoverCardExtrasView(FindTabCallback find_tab,
                                         base::RepeatingClosure dismiss,
                                         bool actions_enabled,
                                         views::View* tab_card_slot)
    : find_tab_(std::move(find_tab)),
      dismiss_(std::move(dismiss)),
      actions_enabled_(actions_enabled && tab_card_slot),
      tab_card_slot_(tab_card_slot) {
  // A box layout, which gives nothing to the panel while it's hidden.
  SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical));

  // The split panel: each half's title row, then its domain, laid out as the
  // single tab's card is (GetHoverCardTitleRowMargins()).
  split_panel_ = AddChildView(std::make_unique<views::View>());
  auto* split_layout =
      split_panel_->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kVertical,
          gfx::Insets::TLBR(kTextInset - kTitleNudge, kTextInset, kTextInset,
                            kTextInset - kActionOverhang)));
  split_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);

  for (size_t i = 0; i < halves_.size(); ++i) {
    Half& half = halves_[i];
    auto* row = split_panel_->AddChildView(std::make_unique<views::View>());
    if (i > 0) {
      row->SetProperty(views::kMarginsKey,
                       gfx::Insets::TLBR(kHalfSpacing, 0, 0, 0));
    }
    half.title = row->AddChildView(std::make_unique<views::Label>(
        std::u16string(), CONTEXT_TAB_HOVER_CARD_TITLE,
        views::style::STYLE_BODY_3_EMPHASIS));
    half.title->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    half.title->SetElideBehavior(gfx::ELIDE_TAIL);
    half.title->SetEnabledColor(kColorTabHoverCardForeground);
    half.title->SetBackgroundColor(kColorTabHoverCardBackground);
    half.title->SetCanProcessEventsWithinSubtree(false);
    half.slot = SetUpHoverCardTitleRow(row, half.title);

    half.domain = split_panel_->AddChildView(std::make_unique<views::Label>(
        std::u16string(), views::style::CONTEXT_DIALOG_BODY_TEXT,
        views::style::STYLE_BODY_4));
    half.domain->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    half.domain->SetElideBehavior(gfx::ELIDE_HEAD);
    half.domain->SetEnabledColor(kColorTabHoverCardSecondaryText);
    half.domain->SetBackgroundColor(kColorTabHoverCardBackground);
    half.domain->SetCanProcessEventsWithinSubtree(false);
    // The row reaches past the title's first line; the domain sits 4 DIPs
    // below the line, and keeps the text's right edge.
    half.domain->SetProperty(
        views::kMarginsKey,
        gfx::Insets::TLBR(kTitleDomainSpacing - kTitleNudge, 0, 0,
                          kActionOverhang));
  }
  split_panel_->SetVisible(false);

  // The buttons, which start in the single tab's row and move to a half's
  // row for a split (PlaceActions()).
  if (actions_enabled_) {
    actions_ = tab_card_slot_->AddChildView(std::make_unique<views::View>());
    actions_->SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal, gfx::Insets(),
        kActionButtonSpacing));

    mute_button_ =
        actions_->AddChildView(std::make_unique<HoverCardActionButton>(
            base::BindRepeating(&HoverCardExtrasView::ToggleSiteMuted,
                                base::Unretained(this)),
            vector_icons::kVolumeUpIcon, kActionIconSize));
    pin_button_ =
        actions_->AddChildView(std::make_unique<HoverCardActionButton>(
            base::BindRepeating(&HoverCardExtrasView::TogglePinned,
                                base::Unretained(this)),
            ::kKeepIcon, kActionIconSize));
    bookmark_button_ =
        actions_->AddChildView(std::make_unique<HoverCardActionButton>(
            base::BindRepeating(&HoverCardExtrasView::ToggleBookmark,
                                base::Unretained(this)),
            rime::kBookmarkIcon, kActionIconSize));
    split_button_ =
        actions_->AddChildView(std::make_unique<HoverCardActionButton>(
            base::BindRepeating(&HoverCardExtrasView::SplitWithActive,
                                base::Unretained(this)),
            ::kSplitSceneIcon, kActionIconSize));
    split_button_->SetLabel(u"Split with current tab");
    actions_->SetVisible(false);
  }
}

HoverCardExtrasView::~HoverCardExtrasView() {
  // The buttons may live in Chromium's card, which can go first.
  mute_button_ = nullptr;
  pin_button_ = nullptr;
  bookmark_button_ = nullptr;
  split_button_ = nullptr;
  actions_ = nullptr;
}

bool HoverCardExtrasView::Update(const HoverCardAnchorTarget* target) {
  tabs::TabInterface* tab =
      target && find_tab_ ? find_tab_.Run(target) : nullptr;
  tab_ = tab ? tab->GetHandle() : tabs::TabHandle();
  const std::optional<size_t> half = UpdateSplit(tab);
  PlaceActions(half ? halves_[*half].slot.get() : tab_card_slot_.get());
  UpdateActions(tab);
  return half.has_value();
}

std::optional<size_t> HoverCardExtrasView::UpdateSplit(
    tabs::TabInterface* tab) {
  std::vector<tabs::TabInterface*> tabs;
  if (tab && tab->IsSplit() && tab->GetSplit().has_value() &&
      tab->GetBrowserWindowInterface() &&
      tab->GetBrowserWindowInterface()->GetTabStripModel()) {
    if (split_tabs::SplitTabData* split =
            tab->GetBrowserWindowInterface()->GetTabStripModel()->GetSplitData(
                tab->GetSplit().value())) {
      tabs = split->ListTabs();
    }
  }
  const auto it = std::find(tabs.begin(), tabs.end(), tab);
  if (tabs.size() != halves_.size() || it == tabs.end()) {
    split_panel_->SetVisible(false);
    return std::nullopt;
  }

  for (size_t i = 0; i < halves_.size(); ++i) {
    Half& half = halves_[i];
    const tabs::TabData data = tabs::TabData::FromTabInterface(tabs[i]);
    std::u16string title = data.title;
    if (title.empty()) {
      title = base::UTF8ToUTF16(GetBookmarkUrl(data).spec());
    }
    half.title->SetText(title);
    const std::u16string domain = FormatDomain(data);
    half.domain->SetText(domain);
    half.domain->SetVisible(!domain.empty());
  }
  split_panel_->SetVisible(true);
  return static_cast<size_t>(it - tabs.begin());
}

void HoverCardExtrasView::PlaceActions(views::View* slot) {
  if (!actions_ || !slot || actions_->parent() == slot) {
    return;
  }
  views::View* const parent = actions_->parent();
  std::unique_ptr<views::View> owned =
      parent->RemoveChildViewT(actions_.get());
  parent->InvalidateLayout();
  slot->AddChildView(std::move(owned));
}

void HoverCardExtrasView::UpdateActions(tabs::TabInterface* tab) {
  if (!actions_) {
    return;
  }
  TabStripModel* model =
      tab && tab->GetBrowserWindowInterface()
          ? tab->GetBrowserWindowInterface()->GetTabStripModel()
          : nullptr;
  if (!tab || !model) {
    actions_->SetVisible(false);
    return;
  }
  actions_->SetVisible(true);

  // Mute site, as in the tab's menu, while the tab plays sound or is muted.
  // The icon shows the site's state: a speaker, or a crossed-out one when
  // the site is muted.
  content::WebContents* const contents = tab->GetContents();
  const bool has_sound =
      contents && (contents->IsCurrentlyAudible() || contents->IsAudioMuted());
  mute_button_->SetVisible(has_sound);
  if (has_sound) {
    const bool will_mute = model->WillContextMenuMuteSites(tab_);
    mute_button_->SetIcon(will_mute ? vector_icons::kVolumeUpIcon
                                    : vector_icons::kVolumeOffIcon);
    mute_button_->SetLabel(will_mute ? u"Mute site" : u"Unmute site");
  }

  const bool pinned = tab->IsPinned();
  pin_button_->SetOn(pinned);
  pin_button_->SetLabel(pinned ? u"Unpin tab" : u"Pin tab");

  const tabs::TabData data = tabs::TabData::FromTabInterface(tab);
  const GURL url = GetBookmarkUrl(data);
  bookmarks::BookmarkModel* bookmarks = GetBookmarkModel(tab);
  const bool can_bookmark = bookmarks && url.is_valid();
  const bool bookmarked =
      can_bookmark && bookmarks::IsBookmarkedByUser(bookmarks, url);
  bookmark_button_->SetVisible(can_bookmark);
  bookmark_button_->SetOn(bookmarked);
  bookmark_button_->SetLabel(bookmarked ? u"Remove bookmark" : u"Bookmark");

  // As in the tab's menu, "Split with current tab" is for a tab beside a
  // current tab that isn't split; the menu offers other items otherwise.
  const tabs::TabInterface* active = model->GetActiveTab();
  split_button_->SetVisible(active && active != tab && !tab->IsActivated() &&
                            !tab->IsSplit() && !active->IsSplit());
  actions_->InvalidateLayout();
  PreferredSizeChanged();
}

void HoverCardExtrasView::ToggleSiteMuted() {
  tabs::TabInterface* tab = tab_.Get();
  if (!tab || !tab->GetBrowserWindowInterface() ||
      !tab->GetBrowserWindowInterface()->GetTabStripModel()) {
    return;
  }
  // The same path as the tab menu's "Mute site", which also covers the other
  // selected tabs when this one is selected.
  tab->GetBrowserWindowInterface()
      ->GetTabStripModel()
      ->ExecuteContextMenuCommand(tab_, TabStripModel::CommandToggleSiteMuted);
  UpdateActions(tab);
}

void HoverCardExtrasView::TogglePinned() {
  tabs::TabInterface* tab = tab_.Get();
  if (!tab || !tab->GetBrowserWindowInterface() ||
      !tab->GetBrowserWindowInterface()->GetTabStripModel()) {
    return;
  }
  // The tab moves to or from the pinned tiles, away from the card.
  const base::RepeatingClosure dismiss = dismiss_;
  tab->GetBrowserWindowInterface()
      ->GetTabStripModel()
      ->ExecuteContextMenuCommand(tab_, TabStripModel::CommandTogglePinned);
  if (dismiss) {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(FROM_HERE,
                                                                dismiss);
  }
}

void HoverCardExtrasView::ToggleBookmark() {
  tabs::TabInterface* tab = tab_.Get();
  bookmarks::BookmarkModel* bookmarks = GetBookmarkModel(tab);
  if (!bookmarks) {
    return;
  }
  const tabs::TabData data = tabs::TabData::FromTabInterface(tab);
  const GURL url = GetBookmarkUrl(data);
  if (!url.is_valid()) {
    return;
  }
  if (bookmarks::IsBookmarkedByUser(bookmarks, url)) {
    bookmarks::RemoveAllBookmarks(bookmarks, url, FROM_HERE);
  } else {
    bookmarks::AddIfNotBookmarked(bookmarks, url, data.title);
  }
  UpdateActions(tab);
}

void HoverCardExtrasView::SplitWithActive() {
  tabs::TabInterface* tab = tab_.Get();
  if (!tab || !tab->GetBrowserWindowInterface() ||
      !tab->GetBrowserWindowInterface()->GetTabStripModel()) {
    return;
  }
  TabStripModel* model = tab->GetBrowserWindowInterface()->GetTabStripModel();
  if (!model->IsContextMenuCommandEnabled(tab_,
                                          TabStripModel::CommandAddToSplit)) {
    return;
  }
  const base::RepeatingClosure dismiss = dismiss_;
  // The same path as the tab menu's "New split with current tab".
  model->ExecuteContextMenuCommand(tab_, TabStripModel::CommandAddToSplit);
  if (dismiss) {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(FROM_HERE,
                                                                dismiss);
  }
}

BEGIN_METADATA(HoverCardExtrasView)
END_METADATA

}  // namespace rime
