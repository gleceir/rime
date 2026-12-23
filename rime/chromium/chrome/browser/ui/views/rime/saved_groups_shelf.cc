// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/saved_groups_shelf.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/uuid.h"
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_group_sync/tab_group_sync_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/tabs/saved_tab_groups/saved_tab_group_utils.h"
#include "chrome/browser/ui/tabs/tab_group_theme.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/browser/ui/views/rime/frame_chip_colors.h"
#include "chrome/browser/ui/views/tabs/vertical/vertical_tab_strip_scroll_bar.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "components/saved_tab_groups/public/saved_tab_group.h"
#include "components/saved_tab_groups/public/tab_group_sync_service.h"
#include "components/saved_tab_groups/public/types.h"
#include "components/tab_groups/tab_group_color.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/text_constants.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/controls/menu/menu_types.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace rime {
namespace {

using tab_groups::SavedTabGroup;
using tab_groups::TabGroupSyncService;

// The header: a label over the list, like a section label, with a chevron at
// the trailing end where a tab's close button is.
constexpr int kHeaderHeight = 28;
constexpr int kHeaderLeadingInset = 7;
constexpr int kHeaderTrailingInset = 7;
constexpr int kChevronSize = 16;
// Room between the tab list and the header.
constexpr int kShelfTopMargin = 6;

// Rows: the dot is centered where a tab's favicon is, and the title starts
// where a tab's does.
constexpr int kDotSize = 8;
constexpr int kRowLeadingInset = 11;
constexpr int kDotTitleSpacing = 12;
constexpr int kTitleCountSpacing = 6;
constexpr int kRowTrailingInset = 10;
constexpr int kMaxVisibleRows = 6;
constexpr int kMaxTooltipTabs = 8;

enum Command {
  kOpen = 1,
  kOpenInNewWindow,
  kDelete,
};

int GetRowHeight() {
  return GetLayoutConstant(LayoutConstant::kVerticalTabHeight);
}

std::u16string GetTabCountText(size_t count) {
  return count == 1 ? std::u16string(u"1 tab")
                    : base::NumberToString16(count) + u" tabs";
}

// What one row shows, compared to skip rebuilding the list when an update
// doesn't change it.
struct RowData {
  base::Uuid guid;
  std::u16string title;
  tab_groups::TabGroupColorId color = tab_groups::TabGroupColorId::kGrey;
  size_t tab_count = 0;
  std::u16string tooltip;

  bool operator==(const RowData&) const = default;
};

RowData MakeRowData(const SavedTabGroup& group) {
  RowData data;
  data.guid = group.saved_guid();
  data.title = group.title();
  data.color = group.color();
  data.tab_count = group.saved_tabs().size();

  // Up to kMaxTooltipTabs titles, one per line.
  std::u16string tooltip;
  size_t listed = 0;
  for (const auto& tab : group.saved_tabs()) {
    if (listed == kMaxTooltipTabs) {
      break;
    }
    if (!tooltip.empty()) {
      tooltip += u"\n";
    }
    tooltip += tab.title().empty() ? base::UTF8ToUTF16(tab.url().spec())
                                   : tab.title();
    ++listed;
  }
  if (data.tab_count > listed) {
    tooltip += u"\nand " + base::NumberToString16(data.tab_count - listed) +
               u" more";
  }
  data.tooltip = std::move(tooltip);
  return data;
}

// A dot in the group's color, looked up as the group header's is.
class SavedGroupDot : public views::View {
  METADATA_HEADER(SavedGroupDot, views::View)

 public:
  explicit SavedGroupDot(tab_groups::TabGroupColorId color) : color_(color) {
    SetCanProcessEventsWithinSubtree(false);
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(kDotSize, kDotSize);
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const ui::ColorProvider* const color_provider = GetColorProvider();
    if (!color_provider) {
      return;
    }
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(color_provider->GetColor(GetTabGroupTabStripColorId(
        color_, GetWidget() && GetWidget()->ShouldPaintAsActive())));
    canvas->DrawCircle(gfx::RectF(GetContentsBounds()).CenterPoint(),
                       kDotSize / 2.0f, flags);
  }

 private:
  const tab_groups::TabGroupColorId color_;
};

BEGIN_METADATA(SavedGroupDot)
END_METADATA

// One closed group: its dot, its title and how many tabs it has, on the
// hovered tab's chip under the pointer.
class SavedGroupRow : public views::Button {
  METADATA_HEADER(SavedGroupRow, views::Button)

 public:
  SavedGroupRow(PressedCallback callback, const RowData& data)
      : views::Button(std::move(callback)), guid_(data.guid) {
    SetTriggerableEventFlags(ui::EF_LEFT_MOUSE_BUTTON |
                             ui::EF_MIDDLE_MOUSE_BUTTON);
    SetTooltipText(data.tooltip);
    // The focus ring follows the hover chip.
    views::InstallRoundRectHighlightPathGenerator(
        this, gfx::Insets(),
        GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius));
    const std::u16string count_text = GetTabCountText(data.tab_count);
    const std::u16string name =
        data.title.empty() ? count_text : data.title + u", " + count_text;
    GetViewAccessibility().SetName(name);
    GetViewAccessibility().SetDescription(u"Closed tab group");

    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::TLBR(0, kRowLeadingInset, 0, kRowTrailingInset)));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    auto* dot = AddChildView(std::make_unique<SavedGroupDot>(data.color));
    dot->SetProperty(views::kMarginsKey,
                     gfx::Insets::TLBR(0, 0, 0, kDotTitleSpacing));

    // An untitled group is named by its tab count, like its header.
    title_ = AddChildView(std::make_unique<views::Label>(
        data.title.empty() ? count_text : data.title));
    // The same size as tab titles in the sidebar.
    title_->SetFontList(title_->font_list().DeriveWithSizeDelta(2));
    title_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    title_->SetElideBehavior(gfx::FADE_TAIL);
    title_->SetAutoColorReadabilityEnabled(false);
    title_->SetBackgroundColor(SK_ColorTRANSPARENT);
    title_->SetCanProcessEventsWithinSubtree(false);
    title_->GetViewAccessibility().SetIsIgnored(true);
    layout->SetFlexForView(title_, 1);

    if (!data.title.empty()) {
      count_ = AddChildView(std::make_unique<views::Label>(
          base::NumberToString16(data.tab_count)));
      count_->SetAutoColorReadabilityEnabled(false);
      count_->SetBackgroundColor(SK_ColorTRANSPARENT);
      count_->SetCanProcessEventsWithinSubtree(false);
      count_->GetViewAccessibility().SetIsIgnored(true);
      count_->SetProperty(views::kMarginsKey,
                          gfx::Insets::TLBR(0, kTitleCountSpacing, 0, 0));
    }
  }

  const base::Uuid& guid() const { return guid_; }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    // The sidebar sets the width; long titles fade out.
    return gfx::Size(0, GetRowHeight());
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    UpdateColors();
  }

  void OnPaintBackground(gfx::Canvas* canvas) override {
    if (GetState() != STATE_HOVERED && GetState() != STATE_PRESSED) {
      return;
    }
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(
        GetFrameChipColor(*GetColorProvider(), FrameChip::kHoveredTab));
    canvas->DrawRoundRect(
        gfx::RectF(GetLocalBounds()),
        GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius), flags);
  }

  // views::Button:
  void StateChanged(ButtonState old_state) override {
    views::Button::StateChanged(old_state);
    UpdateColors();
    SchedulePaint();
  }

 private:
  void UpdateColors() {
    const ui::ColorProvider* const color_provider = GetColorProvider();
    if (!color_provider) {
      return;
    }
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    title_->SetEnabledColor(GetFrameTabTitleColor(
        *color_provider, /*active=*/false, /*hovered=*/hovered));
    if (count_) {
      count_->SetEnabledColor(GetFrameTabTitleColor(
          *color_provider, /*active=*/false, /*hovered=*/false));
    }
  }

  const base::Uuid guid_;
  raw_ptr<views::Label> title_ = nullptr;
  raw_ptr<views::Label> count_ = nullptr;
};

BEGIN_METADATA(SavedGroupRow)
END_METADATA

// "Saved groups", dim, with a chevron that folds the list away.
class ShelfHeader : public views::Button {
  METADATA_HEADER(ShelfHeader, views::Button)

 public:
  explicit ShelfHeader(PressedCallback callback)
      : views::Button(std::move(callback)) {
    GetViewAccessibility().SetName(u"Saved groups");
    views::InstallRoundRectHighlightPathGenerator(
        this, gfx::Insets(),
        GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius));

    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::TLBR(0, kHeaderLeadingInset, 0, kHeaderTrailingInset)));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    label_ = AddChildView(std::make_unique<views::Label>(u"Saved groups"));
    label_->SetFontList(
        label_->font_list().DeriveWithWeight(gfx::Font::Weight::MEDIUM));
    label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    label_->SetAutoColorReadabilityEnabled(false);
    label_->SetBackgroundColor(SK_ColorTRANSPARENT);
    label_->SetCanProcessEventsWithinSubtree(false);
    label_->GetViewAccessibility().SetIsIgnored(true);
    layout->SetFlexForView(label_, 1);

    chevron_ = AddChildView(std::make_unique<views::ImageView>());
    chevron_->SetImageSize(gfx::Size(kChevronSize, kChevronSize));
    chevron_->SetCanProcessEventsWithinSubtree(false);
    chevron_->GetViewAccessibility().SetIsIgnored(true);
  }

  void SetListCollapsed(bool collapsed) {
    if (collapsed_ == collapsed) {
      return;
    }
    collapsed_ = collapsed;
    if (collapsed) {
      GetViewAccessibility().SetIsCollapsed();
    } else {
      GetViewAccessibility().SetIsExpanded();
    }
    UpdateColors();
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(0, kHeaderHeight);
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    UpdateColors();
  }

  // views::Button:
  void StateChanged(ButtonState old_state) override {
    views::Button::StateChanged(old_state);
    UpdateColors();
  }

 private:
  void UpdateColors() {
    const ui::ColorProvider* const color_provider = GetColorProvider();
    if (!color_provider) {
      return;
    }
    // Dim at rest, a step brighter under the pointer, like a group's title.
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    const SkColor color = GetFrameTabTitleColor(
        *color_provider, /*active=*/false, /*hovered=*/hovered);
    label_->SetEnabledColor(color);
    chevron_->SetImage(ui::ImageModel::FromVectorIcon(
        collapsed_.value_or(false) ? kKeyboardArrowRightIcon
                                   : kKeyboardArrowDownIcon,
        color, kChevronSize));
    chevron_->SetFlipCanvasOnPaintForRTLUI(collapsed_.value_or(false));
  }

  std::optional<bool> collapsed_;
  raw_ptr<views::Label> label_ = nullptr;
  raw_ptr<views::ImageView> chevron_ = nullptr;
};

BEGIN_METADATA(ShelfHeader)
END_METADATA

class SavedGroupsShelfView : public views::View,
                             public TabGroupSyncService::Observer,
                             public views::ContextMenuController,
                             public ui::SimpleMenuModel::Delegate {
  METADATA_HEADER(SavedGroupsShelfView, views::View)

 public:
  SavedGroupsShelfView(BrowserWindowInterface* browser,
                       tabs::VerticalTabStripStateController* state_controller)
      : browser_(browser), state_controller_(state_controller) {
    SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical));
    const int horizontal_padding =
        GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding);
    SetProperty(views::kMarginsKey,
                gfx::Insets::TLBR(kShelfTopMargin, horizontal_padding, 0,
                                  horizontal_padding));
    GetViewAccessibility().SetRole(ax::mojom::Role::kGroup);
    GetViewAccessibility().SetName(u"Saved groups");

    header_ = AddChildView(std::make_unique<ShelfHeader>(base::BindRepeating(
        &SavedGroupsShelfView::ToggleCollapsed, base::Unretained(this))));

    scroll_view_ = AddChildView(std::make_unique<views::ScrollView>());
    scroll_view_->SetHorizontalScrollBarMode(
        views::ScrollView::ScrollBarMode::kDisabled);
    scroll_view_->SetBackgroundColor(std::nullopt);
    scroll_view_->SetDrawOverflowIndicator(false);
    scroll_view_->SetOverflowGradientMask(
        views::ScrollView::GradientDirection::kVertical);
    scroll_view_->SetVerticalScrollBar(
        std::make_unique<VerticalTabStripScrollBar>(state_controller_));
    scroll_view_->ClipHeightTo(0, kMaxVisibleRows * GetRowHeight());
    rows_ = scroll_view_->SetContents(std::make_unique<views::BoxLayoutView>());
    rows_->SetOrientation(views::BoxLayout::Orientation::kVertical);

    Profile* const profile = browser_ ? browser_->GetProfile() : nullptr;
    if (profile && profile->IsRegularProfile()) {
      service_ = tab_groups::TabGroupSyncServiceFactory::GetForProfile(profile);
      pref_change_registrar_.Init(profile->GetPrefs());
      pref_change_registrar_.Add(
          prefs::kSavedGroupsShelfEnabled,
          base::BindRepeating(&SavedGroupsShelfView::UpdateVisibility,
                              base::Unretained(this)));
      pref_change_registrar_.Add(
          prefs::kSavedGroupsShelfCollapsed,
          base::BindRepeating(&SavedGroupsShelfView::UpdateCollapsed,
                              base::Unretained(this)));
    }
    if (service_) {
      service_observation_.Observe(service_.get());
    }

    if (state_controller_) {
      collapse_state_subscription_ =
          state_controller_->RegisterOnCollapseChanged(base::BindRepeating(
              [](SavedGroupsShelfView* shelf,
                 tabs::VerticalTabStripCollapseState) {
                shelf->UpdateVisibility();
              },
              base::Unretained(this)));
    }

    UpdateCollapsed();
    Refresh();
  }

  SavedGroupsShelfView(const SavedGroupsShelfView&) = delete;
  SavedGroupsShelfView& operator=(const SavedGroupsShelfView&) = delete;
  ~SavedGroupsShelfView() override = default;

  // views::View:
  void AddedToWidget() override {
    paint_as_active_subscription_ =
        GetWidget()->RegisterPaintAsActiveChangedCallback(base::BindRepeating(
            &SavedGroupsShelfView::OnPaintAsActiveChanged,
            base::Unretained(this)));
  }

  void RemovedFromWidget() override { paint_as_active_subscription_ = {}; }

  // TabGroupSyncService::Observer:
  void OnInitialized() override { ScheduleRefresh(); }
  void OnWillBeDestroyed() override {
    service_observation_.Reset();
    service_ = nullptr;
    ScheduleRefresh();
  }
  void OnTabGroupAdded(const SavedTabGroup& group,
                       tab_groups::TriggerSource source) override {
    ScheduleRefresh();
  }
  void OnTabGroupUpdated(const SavedTabGroup& group,
                         tab_groups::TriggerSource source) override {
    ScheduleRefresh();
  }
  void OnTabGroupRemoved(const tab_groups::LocalTabGroupID& local_id,
                         tab_groups::TriggerSource source) override {
    ScheduleRefresh();
  }
  void OnTabGroupRemoved(const base::Uuid& sync_id,
                         tab_groups::TriggerSource source) override {
    ScheduleRefresh();
  }
  void OnTabGroupMigrated(const SavedTabGroup& new_group,
                          const base::Uuid& old_sync_id,
                          tab_groups::TriggerSource source) override {
    ScheduleRefresh();
  }
  void OnTabGroupLocalIdChanged(
      const base::Uuid& sync_id,
      const std::optional<tab_groups::LocalTabGroupID>& local_id) override {
    ScheduleRefresh();
  }

  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(
      views::View* source,
      const gfx::Point& point,
      ui::mojom::MenuSourceType source_type) override {
    auto* const row = views::AsViewClass<SavedGroupRow>(source);
    if (!row) {
      return;
    }
    context_menu_guid_ = row->guid();
    menu_model_ = std::make_unique<ui::SimpleMenuModel>(this);
    menu_model_->AddItem(kOpen, u"Open");
    menu_model_->AddItem(kOpenInNewWindow, u"Open in new window");
    menu_model_->AddSeparator(ui::NORMAL_SEPARATOR);
    menu_model_->AddItem(kDelete, u"Delete");
    menu_runner_ = std::make_unique<views::MenuRunner>(
        menu_model_.get(), views::MenuRunner::CONTEXT_MENU);
    menu_runner_->RunMenuAt(GetWidget(), nullptr, gfx::Rect(point, gfx::Size()),
                            views::MenuAnchorPosition::kTopLeft, source_type);
  }

  // ui::SimpleMenuModel::Delegate:
  void ExecuteCommand(int command_id, int event_flags) override {
    if (!context_menu_guid_.is_valid()) {
      return;
    }
    const base::Uuid guid = context_menu_guid_;
    switch (command_id) {
      case kOpen:
        Open(guid, /*new_window=*/false);
        break;
      case kOpenInNewWindow:
        Open(guid, /*new_window=*/true);
        break;
      case kDelete:
        if (service_ && service_->GetGroup(guid)) {
          tab_groups::SavedTabGroupUtils::DeleteSavedGroup(browser_, guid);
        }
        break;
    }
  }

 private:
  bool IsEnabled() const {
    return pref_change_registrar_.prefs() &&
           pref_change_registrar_.prefs()->GetBoolean(
               prefs::kSavedGroupsShelfEnabled);
  }

  bool IsListCollapsed() const {
    return pref_change_registrar_.prefs() &&
           pref_change_registrar_.prefs()->GetBoolean(
               prefs::kSavedGroupsShelfCollapsed);
  }

  void UpdateVisibility() {
    const bool sidebar_expanded =
        !state_controller_ || state_controller_->GetCollapseState() ==
                                  tabs::VerticalTabStripCollapseState::kExpanded;
    SetVisible(service_ && IsEnabled() && sidebar_expanded &&
               !row_data_.empty());
  }

  void UpdateCollapsed() {
    const bool collapsed = IsListCollapsed();
    header_->SetListCollapsed(collapsed);
    scroll_view_->SetVisible(!collapsed);
  }

  void ToggleCollapsed() {
    if (PrefService* const pref_service = pref_change_registrar_.prefs()) {
      pref_service->SetBoolean(prefs::kSavedGroupsShelfCollapsed,
                               !IsListCollapsed());
    }
  }

  // Updates come in bursts, and some while a row's own click runs, so the
  // list is rebuilt later, once.
  void ScheduleRefresh() {
    if (refresh_pending_) {
      return;
    }
    refresh_pending_ = true;
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&SavedGroupsShelfView::Refresh,
                                  weak_ptr_factory_.GetWeakPtr()));
  }

  void Refresh() {
    refresh_pending_ = false;

    // Groups that are saved but not open in any window, newest first.
    std::vector<SavedTabGroup> groups;
    if (service_) {
      for (SavedTabGroup& group : service_->GetAllGroups()) {
        if (group.local_group_id().has_value() || group.saved_tabs().empty() ||
            group.is_hidden()) {
          continue;
        }
        groups.push_back(std::move(group));
      }
    }
    std::sort(groups.begin(), groups.end(),
              [](const SavedTabGroup& a, const SavedTabGroup& b) {
                return a.update_time() > b.update_time();
              });
    std::vector<RowData> row_data;
    row_data.reserve(groups.size());
    for (const SavedTabGroup& group : groups) {
      row_data.push_back(MakeRowData(group));
    }

    if (row_data != row_data_) {
      row_data_ = std::move(row_data);
      rows_->RemoveAllChildViews();
      for (const RowData& data : row_data_) {
        auto* const row = rows_->AddChildView(std::make_unique<SavedGroupRow>(
            base::BindRepeating(&SavedGroupsShelfView::OnRowPressed,
                                base::Unretained(this), data.guid),
            data));
        row->set_context_menu_controller(this);
      }
      PreferredSizeChanged();
    }
    UpdateVisibility();
  }

  void OnRowPressed(const base::Uuid& guid, const ui::Event& event) {
    const bool new_window =
        event.IsControlDown() ||
        (event.IsMouseEvent() &&
         event.AsMouseEvent()->IsOnlyMiddleMouseButton());
    Open(guid, new_window);
  }

  // Opens the group at the end of this window's tab strip and switches to
  // its first tab, or moves it from there to a new window.
  void Open(const base::Uuid& guid, bool new_window) {
    if (!service_ || !browser_) {
      return;
    }
    const std::optional<SavedTabGroup> group = service_->GetGroup(guid);
    if (!group || group->saved_tabs().empty()) {
      return;
    }
    // OpenOrMoveSavedGroupToNewWindow() CHECKs that the group opened, which
    // fails when none of its addresses can be opened, so open it first.
    const std::optional<tab_groups::LocalTabGroupID> local_id =
        tab_groups::SavedTabGroupUtils::OpenSavedTabGroup(
            browser_, guid, tab_groups::OpeningSource::kOpenedFromRevisitUi,
            service_);
    if (!local_id || !new_window) {
      return;
    }
    tab_groups::SavedTabGroupUtils::OpenOrMoveSavedGroupToNewWindow(browser_,
                                                                    guid);
  }

  void OnPaintAsActiveChanged() {
    // The dots dim with the window, like group headers.
    for (views::View* row : rows_->children()) {
      row->SchedulePaint();
    }
  }

  const raw_ptr<BrowserWindowInterface> browser_;
  const raw_ptr<tabs::VerticalTabStripStateController> state_controller_;
  raw_ptr<TabGroupSyncService> service_ = nullptr;

  raw_ptr<ShelfHeader> header_ = nullptr;
  raw_ptr<views::ScrollView> scroll_view_ = nullptr;
  raw_ptr<views::BoxLayoutView> rows_ = nullptr;
  std::vector<RowData> row_data_;
  bool refresh_pending_ = false;

  base::Uuid context_menu_guid_;
  std::unique_ptr<ui::SimpleMenuModel> menu_model_;
  std::unique_ptr<views::MenuRunner> menu_runner_;

  PrefChangeRegistrar pref_change_registrar_;
  base::CallbackListSubscription collapse_state_subscription_;
  base::CallbackListSubscription paint_as_active_subscription_;
  base::ScopedObservation<TabGroupSyncService, TabGroupSyncService::Observer>
      service_observation_{this};

  base::WeakPtrFactory<SavedGroupsShelfView> weak_ptr_factory_{this};
};

BEGIN_METADATA(SavedGroupsShelfView)
END_METADATA

}  // namespace

std::unique_ptr<views::View> CreateSavedGroupsShelf(
    BrowserWindowInterface* browser,
    tabs::VerticalTabStripStateController* state_controller) {
  return std::make_unique<SavedGroupsShelfView>(browser, state_controller);
}

}  // namespace rime
