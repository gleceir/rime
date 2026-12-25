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
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/tabs/tab_data.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_style.h"
#include "chrome/browser/ui/thumbnails/thumbnail_image.h"
#include "chrome/browser/ui/views/chrome_typography.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/rime/aside_icons.h"
#include "chrome/browser/ui/views/tabs/hovercard/hover_card_anchor_target.h"
#include "chrome/browser/ui/views/tabs/hovercard/tab_hover_card_thumbnail_observer.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/split_tab_data.h"
#include "components/url_formatter/url_formatter.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"

namespace rime {

namespace {

// The card's text sits 12 DIPs from its edges, as in Chromium's card.
constexpr int kTextInset = 12;
constexpr int kTitleDomainSpacing = 2;
constexpr int kHalfSpacing = 8;
constexpr int kThumbnailSpacing = 8;
constexpr int kThumbnailTopMargin = 10;
constexpr int kThumbnailCornerRadius = 6;

// The action row: 28 DIP buttons whose icons line up with the text above.
constexpr int kActionButtonSize = 28;
constexpr int kActionButtonCornerRadius = 8;
constexpr int kActionRowInset = kTextInset - (kActionButtonSize - 16) / 2;
constexpr int kActionRowVerticalInset = 6;
constexpr int kActionButtonSpacing = 2;
// The same faint wash as the tab row's buttons (8%), a little stronger
// pressed (14%). At rest the icon is dimmed to 73%, as the New Tab plus is
// when hovered.
constexpr SkAlpha kActionHoverAlpha = 0x14;
constexpr SkAlpha kActionPressedAlpha = 0x24;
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

int GetCardWidth() {
  return TabStyle::Get()->GetPreviewImageSize().width();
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
  const raw_ptr<const gfx::VectorIcon> icon_;
  const int icon_size_;
  bool on_ = false;
};

BEGIN_METADATA(HoverCardActionButton)
END_METADATA

// One half's page preview, cropped to fill its box from the top, with
// rounded corners. Without an image it shows a faint placeholder.
class HoverCardSplitThumbnail : public views::View {
  METADATA_HEADER(HoverCardSplitThumbnail, views::View)

 public:
  explicit HoverCardSplitThumbnail(gfx::Size size) : size_(size) {}

  void SetImage(gfx::ImageSkia image) {
    image_ = std::move(image);
    SchedulePaint();
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return size_;
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const gfx::Rect bounds = GetLocalBounds();
    if (bounds.IsEmpty()) {
      return;
    }
    const SkRRect rrect =
        SkRRect::MakeRectXY(gfx::RectToSkRect(bounds), kThumbnailCornerRadius,
                            kThumbnailCornerRadius);
    if (image_.isNull() || image_.width() <= 0 || image_.height() <= 0) {
      const SkColor foreground =
          GetColorProvider()->GetColor(kColorTabHoverCardForeground);
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setColor(SkColorSetA(foreground, 0x14));
      canvas->sk_canvas()->drawRRect(rrect, flags);
      return;
    }

    gfx::ScopedCanvas scoped(canvas);
    canvas->sk_canvas()->clipRRect(rrect, true);
    const float scale =
        std::max(static_cast<float>(bounds.width()) / image_.width(),
                 static_cast<float>(bounds.height()) / image_.height());
    const int src_width =
        std::min(image_.width(), static_cast<int>(bounds.width() / scale));
    const int src_height =
        std::min(image_.height(), static_cast<int>(bounds.height() / scale));
    const int src_x = (image_.width() - src_width) / 2;
    canvas->DrawImageInt(image_, src_x, 0, src_width, src_height, bounds.x(),
                         bounds.y(), bounds.width(), bounds.height(),
                         /*filter=*/true);
  }

 private:
  const gfx::Size size_;
  gfx::ImageSkia image_;
};

BEGIN_METADATA(HoverCardSplitThumbnail)
END_METADATA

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
                                         bool show_images)
    : find_tab_(std::move(find_tab)),
      dismiss_(std::move(dismiss)),
      actions_enabled_(actions_enabled),
      show_images_(show_images) {
  SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical));

  // The split panel: both halves' titles and domains, then their previews.
  split_panel_ = AddChildView(std::make_unique<views::View>());
  auto* split_layout =
      split_panel_->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kVertical, gfx::Insets(kTextInset)));
  split_layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);
  split_panel_->SetCanProcessEventsWithinSubtree(false);

  const int thumbnail_width =
      (GetCardWidth() - 2 * kTextInset - kThumbnailSpacing) / 2;
  const gfx::Size thumbnail_size(thumbnail_width, thumbnail_width * 9 / 16);

  for (size_t i = 0; i < halves_.size(); ++i) {
    Half& half = halves_[i];
    auto* text = split_panel_->AddChildView(std::make_unique<views::View>());
    auto* text_layout =
        text->SetLayoutManager(std::make_unique<views::BoxLayout>(
            views::BoxLayout::Orientation::kVertical, gfx::Insets(),
            kTitleDomainSpacing));
    text_layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);
    if (i > 0) {
      text->SetProperty(views::kMarginsKey,
                        gfx::Insets::TLBR(kHalfSpacing, 0, 0, 0));
    }

    half.title = text->AddChildView(std::make_unique<views::Label>(
        std::u16string(), CONTEXT_TAB_HOVER_CARD_TITLE,
        views::style::STYLE_BODY_3_EMPHASIS));
    half.title->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    half.title->SetElideBehavior(gfx::ELIDE_TAIL);
    half.title->SetEnabledColor(kColorTabHoverCardForeground);
    half.title->SetBackgroundColor(kColorTabHoverCardBackground);

    half.domain = text->AddChildView(std::make_unique<views::Label>(
        std::u16string(), views::style::CONTEXT_DIALOG_BODY_TEXT,
        views::style::STYLE_BODY_4));
    half.domain->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    half.domain->SetElideBehavior(gfx::ELIDE_HEAD);
    half.domain->SetEnabledColor(kColorTabHoverCardSecondaryText);
    half.domain->SetBackgroundColor(kColorTabHoverCardBackground);
  }

  thumbnails_ = split_panel_->AddChildView(std::make_unique<views::View>());
  thumbnails_->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kHorizontal, gfx::Insets(),
      kThumbnailSpacing));
  thumbnails_->SetProperty(views::kMarginsKey,
                           gfx::Insets::TLBR(kThumbnailTopMargin, 0, 0, 0));
  for (size_t i = 0; i < halves_.size(); ++i) {
    halves_[i].thumbnail = thumbnails_->AddChildView(
        std::make_unique<HoverCardSplitThumbnail>(thumbnail_size));
  }
  thumbnails_->SetVisible(false);
  split_panel_->SetVisible(false);

  // The action row.
  if (actions_enabled_) {
    actions_ = AddChildView(std::make_unique<views::View>());
    auto* actions_layout =
        actions_->SetLayoutManager(std::make_unique<views::BoxLayout>(
            views::BoxLayout::Orientation::kHorizontal,
            gfx::Insets::VH(kActionRowVerticalInset, kActionRowInset),
            kActionButtonSpacing));
    actions_layout->set_main_axis_alignment(
        views::BoxLayout::MainAxisAlignment::kStart);

    pin_button_ =
        actions_->AddChildView(std::make_unique<HoverCardActionButton>(
            base::BindRepeating(&HoverCardExtrasView::TogglePinned,
                                base::Unretained(this)),
            ::kKeepIcon, 20));
    bookmark_button_ =
        actions_->AddChildView(std::make_unique<HoverCardActionButton>(
            base::BindRepeating(&HoverCardExtrasView::ToggleBookmark,
                                base::Unretained(this)),
            rime::kBookmarkIcon, 18));
    split_button_ =
        actions_->AddChildView(std::make_unique<HoverCardActionButton>(
            base::BindRepeating(&HoverCardExtrasView::SplitWithActive,
                                base::Unretained(this)),
            ::kSplitSceneIcon, 20));
    split_button_->SetLabel(u"Split with current tab");
    actions_->SetVisible(false);
  }
}

HoverCardExtrasView::~HoverCardExtrasView() = default;

bool HoverCardExtrasView::Update(const HoverCardAnchorTarget* target) {
  tabs::TabInterface* tab =
      target && find_tab_ ? find_tab_.Run(target) : nullptr;
  tab_ = tab ? tab->GetHandle() : tabs::TabHandle();
  UpdateSplit(tab);
  UpdateActions(tab);
  return split_panel_->GetVisible();
}

void HoverCardExtrasView::UpdateSplit(tabs::TabInterface* tab) {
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
  if (tabs.size() != halves_.size()) {
    split_panel_->SetVisible(false);
    for (Half& half : halves_) {
      half.subscription = {};
      half.observer.reset();
    }
    return;
  }

  // A split on screen needs no preview of itself.
  const bool show_thumbnails =
      show_images_ && std::none_of(tabs.begin(), tabs.end(),
                                   [](const tabs::TabInterface* half_tab) {
                                     return half_tab->IsActivated();
                                   });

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

    if (!show_thumbnails) {
      half.subscription = {};
      half.observer.reset();
      continue;
    }
    const scoped_refptr<ThumbnailImage>& thumbnail = data.thumbnail;
    const bool has_data = thumbnail && thumbnail->has_data();
    if (!thumbnail || data.is_crashed || (data.is_tab_discarded && !has_data)) {
      half.subscription = {};
      half.observer.reset();
      half.thumbnail->SetImage(gfx::ImageSkia());
      continue;
    }
    if (!half.observer) {
      half.observer = std::make_unique<TabHoverCardThumbnailObserver>();
      half.subscription = half.observer->AddCallback(base::BindRepeating(
          [](base::WeakPtr<HoverCardExtrasView> view, size_t index,
             TabHoverCardThumbnailObserver* observer, gfx::ImageSkia image) {
            if (view) {
              view->OnThumbnail(index, std::move(image));
            }
          },
          weak_ptr_factory_.GetWeakPtr(), i));
    }
    if (half.observer->current_image() != thumbnail) {
      half.thumbnail->SetImage(gfx::ImageSkia());
      half.observer->Observe(thumbnail);
    }
  }
  thumbnails_->SetVisible(show_thumbnails);
  split_panel_->SetVisible(true);
}

void HoverCardExtrasView::OnThumbnail(size_t half, gfx::ImageSkia image) {
  if (half < halves_.size()) {
    halves_[half].thumbnail->SetImage(std::move(image));
  }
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
  PreferredSizeChanged();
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
