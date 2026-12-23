// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/tab_group_preview_bubble.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ref.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/tabs/tab_data.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_user_gesture_details.h"
#include "components/tabs/public/tab_group.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/range/range.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/border.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/menu/menu_controller.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/event_monitor.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/layout/fill_layout.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"

namespace rime {
namespace {

constexpr base::TimeDelta kShowDelay = base::Milliseconds(300);
constexpr base::TimeDelta kHideDelay = base::Milliseconds(200);

constexpr int kBubbleCornerRadius = 10;
constexpr int kBubblePadding = 6;
constexpr int kRowWidth = 260;
constexpr int kRowHeight = 34;
constexpr int kMaxVisibleRows = 10;
constexpr int kIconSize = 16;
// The favicon sits where it does in a sidebar tab.
constexpr int kRowHorizontalInset = 7;
constexpr int kIconTitleSpacing = 8;

// One tab in the list: its favicon and title, on a chip while hovered.
class PreviewRow : public views::Button {
  METADATA_HEADER(PreviewRow, views::Button)

 public:
  PreviewRow(PressedCallback callback, const tabs::TabData& data)
      : views::Button(std::move(callback)) {
    SetTriggerableEventFlags(ui::EF_LEFT_MOUSE_BUTTON |
                             ui::EF_MIDDLE_MOUSE_BUTTON);
    SetFocusBehavior(FocusBehavior::NEVER);
    GetViewAccessibility().SetName(data.title);

    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::VH(0, kRowHorizontalInset), kIconTitleSpacing));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    icon_ = AddChildView(std::make_unique<views::ImageView>());
    icon_->SetImageSize(gfx::Size(kIconSize, kIconSize));
    icon_->SetImage(data.favicon);
    icon_->SetCanProcessEventsWithinSubtree(false);

    title_ = AddChildView(std::make_unique<views::Label>(data.title));
    // The same size as tab titles in the sidebar.
    title_->SetFontList(title_->font_list().DeriveWithSizeDelta(2));
    title_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    title_->SetElideBehavior(gfx::FADE_TAIL);
    title_->SetAutoColorReadabilityEnabled(false);
    title_->SetBackgroundColor(SK_ColorTRANSPARENT);
    title_->SetCanProcessEventsWithinSubtree(false);
    layout->SetFlexForView(title_, 1);
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(kRowWidth, kRowHeight);
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    title_->SetEnabledColor(
        GetColorProvider()->GetColor(ui::kColorMenuItemForeground));
  }

  void OnPaintBackground(gfx::Canvas* canvas) override {
    if (GetState() != STATE_HOVERED && GetState() != STATE_PRESSED) {
      return;
    }
    // The hovered tab's chip, on the menu's color.
    const bool dark = color_utils::IsDark(
        GetColorProvider()->GetColor(ui::kColorMenuBackground));
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(dark ? SkColorSetA(SK_ColorWHITE, 0x1F)
                        : SkColorSetA(SK_ColorBLACK, 0x0F));
    canvas->DrawRoundRect(
        gfx::RectF(GetLocalBounds()),
        GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius), flags);
  }

  // views::Button:
  void StateChanged(ButtonState old_state) override {
    views::Button::StateChanged(old_state);
    SchedulePaint();
  }

 private:
  raw_ptr<views::ImageView> icon_ = nullptr;
  raw_ptr<views::Label> title_ = nullptr;
};

BEGIN_METADATA(PreviewRow)
END_METADATA

}  // namespace

// The bubble's contents: a scrolling list of rows.
class TabGroupPreviewBubbleView : public views::View {
  METADATA_HEADER(TabGroupPreviewBubbleView, views::View)

 public:
  explicit TabGroupPreviewBubbleView(
      base::WeakPtr<TabGroupPreviewController> controller)
      : controller_(std::move(controller)) {
    SetLayoutManager(std::make_unique<views::FillLayout>());
    SetBorder(views::CreateEmptyBorder(kBubblePadding));
    SetNotifyEnterExitOnChild(true);

    scroll_view_ = AddChildView(std::make_unique<views::ScrollView>());
    scroll_view_->SetHorizontalScrollBarMode(
        views::ScrollView::ScrollBarMode::kDisabled);
    scroll_view_->SetBackgroundColor(std::nullopt);
    scroll_view_->SetDrawOverflowIndicator(false);
    scroll_view_->ClipHeightTo(0, kMaxVisibleRows * kRowHeight);
    rows_ = scroll_view_->SetContents(std::make_unique<views::BoxLayoutView>());
    rows_->SetOrientation(views::BoxLayout::Orientation::kVertical);
  }

  void SetTabs(const std::vector<tabs::TabInterface*>& tabs) {
    rows_->RemoveAllChildViews();
    for (tabs::TabInterface* tab : tabs) {
      rows_->AddChildView(std::make_unique<PreviewRow>(
          base::BindRepeating(&TabGroupPreviewBubbleView::OnRowPressed,
                              base::Unretained(this), tab->GetHandle()),
          tabs::TabData::FromTabInterface(tab)));
    }
    PreferredSizeChanged();
  }

  // views::View:
  void OnMouseEntered(const ui::MouseEvent& event) override {
    if (controller_) {
      controller_->OnBubbleHoverChanged(true);
    }
  }

  void OnMouseExited(const ui::MouseEvent& event) override {
    if (controller_) {
      controller_->OnBubbleHoverChanged(false);
    }
  }

 private:
  void OnRowPressed(tabs::TabHandle tab, const ui::Event& event) {
    if (controller_) {
      controller_->OnRowPressed(tab, event);
    }
  }

  const base::WeakPtr<TabGroupPreviewController> controller_;
  raw_ptr<views::ScrollView> scroll_view_ = nullptr;
  raw_ptr<views::BoxLayoutView> rows_ = nullptr;
};

BEGIN_METADATA(TabGroupPreviewBubbleView)
END_METADATA

namespace {

// The sidebar's header, through its TabGroupView.
class HeaderViewSource : public TabGroupPreviewController::Source {
 public:
  HeaderViewSource(TabGroupHeaderView::Delegate& delegate,
                   base::RepeatingCallback<bool()> can_show)
      : delegate_(delegate), can_show_(std::move(can_show)) {}

  // TabGroupPreviewController::Source:
  const TabGroup* GetTabGroup() const override {
    return delegate_->IsValid() ? &delegate_->GetTabGroup() : nullptr;
  }

  bool CanShowPreview() const override {
    return !delegate_->ShouldUseFocusedHeaderStyle() &&
           (can_show_.is_null() || can_show_.Run());
  }

  std::unique_ptr<ExpandOnHoverLock> AcquireExpandOnHoverLock() override {
    return delegate_->AcquireExpandOnHoverLock();
  }

  std::unique_ptr<TabHoverCardController::ScopedHideHoverCardLock>
  AcquireHoverCardHideLock() override {
    return delegate_->AcquireHoverCardHideLock();
  }

 private:
  const raw_ref<TabGroupHeaderView::Delegate> delegate_;
  const base::RepeatingCallback<bool()> can_show_;
};

}  // namespace

std::unique_ptr<ExpandOnHoverLock>
TabGroupPreviewController::Source::AcquireExpandOnHoverLock() {
  return nullptr;
}

std::unique_ptr<TabHoverCardController::ScopedHideHoverCardLock>
TabGroupPreviewController::Source::AcquireHoverCardHideLock() {
  return nullptr;
}

TabGroupPreviewController::TabGroupPreviewController(
    views::View* header,
    TabGroupHeaderView::Delegate& delegate,
    base::RepeatingCallback<bool()> can_show)
    : TabGroupPreviewController(
          header,
          std::make_unique<HeaderViewSource>(delegate, std::move(can_show)),
          views::BubbleBorder::LEFT_TOP) {}

TabGroupPreviewController::TabGroupPreviewController(
    views::View* header,
    std::unique_ptr<Source> source,
    views::BubbleBorder::Arrow arrow)
    : header_(header), source_(std::move(source)), arrow_(arrow) {
  header_observation_.Observe(header_);
}

TabGroupPreviewController::~TabGroupPreviewController() {
  Hide();
}

void TabGroupPreviewController::OnViewRemovedFromWidget(
    views::View* observed_view) {
  Hide();
}

void TabGroupPreviewController::OnViewIsDeleting(views::View* observed_view) {
  Hide();
  header_observation_.Reset();
}

void TabGroupPreviewController::OnWidgetClosing(views::Widget* widget) {
  Hide();
}

void TabGroupPreviewController::OnWidgetDestroying(views::Widget* widget) {
  Hide();
}

void TabGroupPreviewController::OnHeaderHoverChanged(bool hovered) {
  header_hovered_ = hovered;
  if (hovered) {
    hide_timer_.Stop();
    if (!IsShowing() && CanShow()) {
      show_timer_.Start(FROM_HERE, kShowDelay, this,
                        &TabGroupPreviewController::Show);
    }
    return;
  }
  show_timer_.Stop();
  if (IsShowing()) {
    ScheduleHide();
  }
}

void TabGroupPreviewController::OnGroupChanged() {
  if (!IsShowing()) {
    if (!CanShow()) {
      show_timer_.Stop();
    }
    return;
  }
  if (!CanShow()) {
    Hide();
    return;
  }
  // The change may come from a row's own click, so rebuild the rows later.
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&TabGroupPreviewController::RefreshRows,
                                weak_ptr_factory_.GetWeakPtr()));
}

void TabGroupPreviewController::Hide() {
  show_timer_.Stop();
  hide_timer_.Stop();
  bubble_hovered_ = false;
  event_monitor_.reset();
  anchor_widget_observation_.Reset();
  expand_on_hover_lock_.reset();
  hover_card_hide_lock_.reset();
  bubble_ = nullptr;
  if (!widget_) {
    return;
  }
  // This may run from a row's click, or while the group is being deleted, so
  // hide the bubble now and delete it later.
  widget_->Hide();
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](std::unique_ptr<views::Widget> widget,
                        std::unique_ptr<views::BubbleDialogDelegate> delegate) {
                       // The widget must go before its delegate.
                       widget.reset();
                       delegate.reset();
                     },
                     std::move(widget_), std::move(bubble_delegate_)));
}

void TabGroupPreviewController::OnBubbleHoverChanged(bool hovered) {
  bubble_hovered_ = hovered;
  if (hovered) {
    hide_timer_.Stop();
  } else {
    ScheduleHide();
  }
}

void TabGroupPreviewController::OnRowPressed(tabs::TabHandle handle,
                                             const ui::Event& event) {
  tabs::TabInterface* const tab = handle.Get();
  if (!tab || !tab->GetBrowserWindowInterface()) {
    return;
  }
  TabStripModel* const model =
      tab->GetBrowserWindowInterface()->GetTabStripModel();
  if (!model) {
    return;
  }

  if (event.IsMouseEvent() && event.AsMouseEvent()->IsOnlyMiddleMouseButton()) {
    const int index = model->GetIndexOfTab(tab);
    if (index == TabStripModel::kNoTab) {
      return;
    }
    base::WeakPtr<TabGroupPreviewController> self =
        weak_ptr_factory_.GetWeakPtr();
    model->CloseWebContentsAt(index,
                              TabCloseTypes::CLOSE_USER_GESTURE |
                                  TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
    // Closing the group's last tab deletes the group and this controller.
    if (self) {
      self->OnGroupChanged();
    }
    return;
  }

  // Switching to a tab in a collapsed group expands the group.
  Hide();
  model->ActivateTab(tab, TabStripUserGestureDetails(
                              TabStripUserGestureDetails::GestureType::kMouse));
}

void TabGroupPreviewController::OnBubbleClosed(
    views::Widget::ClosedReason reason) {
  Hide();
}

void TabGroupPreviewController::OnEvent(const ui::Event& event) {
  const bool escape = event.type() == ui::EventType::kKeyPressed &&
                      event.AsKeyEvent()->key_code() == ui::VKEY_ESCAPE;
  if (!escape && event.type() != ui::EventType::kMousePressed) {
    return;
  }
  // Don't remove the monitor while it dispatches this event.
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&TabGroupPreviewController::Hide,
                                weak_ptr_factory_.GetWeakPtr()));
}

bool TabGroupPreviewController::CanShow() const {
  const TabGroup* const group = source_->GetTabGroup();
  if (!group || !header_->GetWidget() || !header_->IsDrawn() ||
      views::MenuController::GetActiveInstance()) {
    return false;
  }
  return group->visual_data()->is_collapsed() && !group->is_ephemeral() &&
         group->tab_count() > 0 && source_->CanShowPreview();
}

std::vector<tabs::TabInterface*> TabGroupPreviewController::GetTabs() const {
  std::vector<tabs::TabInterface*> tabs;
  const TabGroup* const group = source_->GetTabGroup();
  if (!group) {
    return tabs;
  }
  tabs::TabInterface* const first_tab = group->GetFirstTab();
  if (!first_tab || !first_tab->GetBrowserWindowInterface()) {
    return tabs;
  }
  const TabStripModel* const model =
      first_tab->GetBrowserWindowInterface()->GetTabStripModel();
  if (!model) {
    return tabs;
  }
  const gfx::Range range = group->ListTabs();
  for (size_t index = range.start(); index < range.end(); ++index) {
    if (tabs::TabInterface* tab =
            model->GetTabAtIndex(static_cast<int>(index))) {
      tabs.push_back(tab);
    }
  }
  return tabs;
}

void TabGroupPreviewController::Show() {
  if (IsShowing() || !CanShow()) {
    return;
  }
  const std::vector<tabs::TabInterface*> tabs = GetTabs();
  if (tabs.empty()) {
    return;
  }

  // In the sidebar, to the right of the header with its top aligned with the
  // header's; in the horizontal tab row, below the header.
  bubble_delegate_ = std::make_unique<views::BubbleDialogDelegate>(
      header_.get(), arrow_, views::BubbleBorder::STANDARD_SHADOW,
      /*autosize=*/true);
  views::BubbleDialogDelegate* const delegate = bubble_delegate_.get();
  delegate->SetShowTitle(false);
  delegate->SetShowCloseButton(false);
  delegate->SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
  delegate->set_margins(gfx::Insets());
  delegate->set_corner_radius(kBubbleCornerRadius);
  delegate->SetBackgroundColor(ui::kColorMenuBackground);
  // Like a hover card: never take focus from the page, and don't close when
  // another window is active.
  delegate->SetCanActivate(false);
  delegate->set_close_on_deactivate(false);
  delegate->set_focus_traversable_from_anchor_view(false);
  delegate->set_highlight_button_when_shown(false);
  // As with hover cards, the header already says what the group holds.
  delegate->SetAccessibleWindowRole(ax::mojom::Role::kNone);
  delegate->set_internal_name("RimeTabGroupPreview");

  auto contents = std::make_unique<TabGroupPreviewBubbleView>(
      weak_ptr_factory_.GetWeakPtr());
  contents->SetTabs(tabs);
  bubble_ = contents.get();
  delegate->SetContentsView(std::move(contents));

  widget_ = views::BubbleDialogDelegate::CreateBubble(
      delegate, base::BindOnce(&TabGroupPreviewController::OnBubbleClosed,
                               weak_ptr_factory_.GetWeakPtr()));
  widget_->ShowInactive();

  // Keep the sidebar as it is, out in its slide-out mode too, and keep tab
  // hover cards away while the list is open.
  expand_on_hover_lock_ = source_->AcquireExpandOnHoverLock();
  hover_card_hide_lock_ = source_->AcquireHoverCardHideLock();

  if (views::Widget* top_level = header_->GetWidget()->GetTopLevelWidget()) {
    anchor_widget_observation_.Observe(top_level);
    event_monitor_ = views::EventMonitor::CreateWindowMonitor(
        this, top_level->GetNativeWindow(),
        {ui::EventType::kKeyPressed, ui::EventType::kMousePressed});
  }
}

void TabGroupPreviewController::ScheduleHide() {
  hide_timer_.Start(
      FROM_HERE, kHideDelay,
      base::BindOnce(
          [](TabGroupPreviewController* controller) {
            if (!controller->header_hovered_ && !controller->bubble_hovered_) {
              controller->Hide();
            }
          },
          base::Unretained(this)));
}

void TabGroupPreviewController::RefreshRows() {
  if (!bubble_) {
    return;
  }
  const std::vector<tabs::TabInterface*> tabs = GetTabs();
  if (tabs.empty() || !CanShow()) {
    Hide();
    return;
  }
  bubble_->SetTabs(tabs);
}

}  // namespace rime
