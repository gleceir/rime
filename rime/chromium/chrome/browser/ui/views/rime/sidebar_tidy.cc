// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/sidebar_tidy.h"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/scoped_multi_source_observation.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "chrome/browser/ui/views/rime/frame_chip_colors.h"
#include "chrome/browser/ui/views/rime/offscreen_tabs_pill.h"
#include "chrome/browser/ui/views/rime/tab_cleanup.h"
#include "chrome/browser/ui/views/tabs/common/tab_strip_view.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tabs/public/tab_interface.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/class_property.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/scoped_layer_animation_settings.h"
#include "ui/events/event.h"
#include "ui/events/event_observer.h"
#include "ui/events/types/event_type.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/font.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/label.h"
#include "ui/views/event_monitor.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_observer.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_observer.h"

DEFINE_UI_CLASS_PROPERTY_KEY(bool, kRimeSidebarTidyViewKey, false)

namespace rime {
namespace {

// Dia's "Clear": small semibold text, dim until the pointer is on it.
constexpr int kFontSize = 11;
constexpr int kLinkHeight = 20;
constexpr int kLinkPadding = 6;
// The text ends where a tab's close button does.
constexpr int kTrailingInset = 10;
// Narrower than this, the sidebar is collapsed to icons.
constexpr int kMinRowWidth = 120;
constexpr base::TimeDelta kFadeDuration = base::Milliseconds(150);

// Tells its owner when a view it watches moves, resizes, shows or hides, or
// is deleted. A separate object, since views::Button is a ViewObserver itself.
class ViewWatcher : public views::ViewObserver {
 public:
  ViewWatcher(base::RepeatingClosure changed,
              base::RepeatingCallback<void(views::View*)> deleting)
      : changed_(std::move(changed)), deleting_(std::move(deleting)) {}
  ViewWatcher(const ViewWatcher&) = delete;
  ViewWatcher& operator=(const ViewWatcher&) = delete;
  ~ViewWatcher() override = default;

  void Add(views::View* view) { observations_.AddObservation(view); }
  void Remove(views::View* view) { observations_.RemoveObservation(view); }

  // views::ViewObserver:
  void OnViewBoundsChanged(views::View* observed_view) override {
    changed_.Run();
  }
  void OnViewVisibilityChanged(views::View* observed_view,
                               views::View* starting_view,
                               bool visible) override {
    changed_.Run();
  }
  void OnViewIsDeleting(views::View* observed_view) override {
    observations_.RemoveObservation(observed_view);
    deleting_.Run(observed_view);
  }

 private:
  base::RepeatingClosure changed_;
  base::RepeatingCallback<void(views::View*)> deleting_;
  base::ScopedMultiSourceObservation<views::View, views::ViewObserver>
      observations_{this};
};

class ClearTabsLink : public views::Button,
                      public TabStripModelObserver,
                      public views::WidgetObserver,
                      public ui::EventObserver {
  METADATA_HEADER(ClearTabsLink, views::Button)

 public:
  using views::Button::OnEvent;

  ClearTabsLink(TabStripView* tab_strip,
                BrowserWindowInterface* browser,
                views::View* sidebar)
      : views::Button(base::BindRepeating(&ClearTabsLink::OnPressed,
                                          base::Unretained(this))),
        tab_strip_(tab_strip),
        browser_(browser),
        sidebar_(sidebar) {
    SetProperty(views::kViewIgnoredByLayoutKey, true);
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    layer()->SetOpacity(0.0f);
    SetVisible(false);
    SetCanProcessEventsWithinSubtree(false);
    // Only there under the pointer, so not a stop for the keyboard.
    SetFocusBehavior(FocusBehavior::ACCESSIBLE_ONLY);
    GetViewAccessibility().SetName(u"Clear unpinned tabs");
    SetTooltipText(u"Close the tabs that aren't pinned or in a group");

    label_ = AddChildView(std::make_unique<views::Label>(u"Clear"));
    label_->SetAutoColorReadabilityEnabled(false);
    label_->SetSubpixelRenderingEnabled(false);
    label_->SetBackgroundColor(SK_ColorTRANSPARENT);
    label_->SetCanProcessEventsWithinSubtree(false);
    label_->GetViewAccessibility().SetIsIgnored(true);
    const gfx::FontList& font = label_->font_list();
    label_->SetFontList(
        font.DeriveWithSizeDelta(kFontSize - font.GetFontSize())
            .DeriveWithWeight(gfx::Font::Weight::SEMIBOLD));

    if (Profile* const profile = browser_->GetProfile()) {
      pref_change_registrar_.Init(profile->GetPrefs());
      pref_change_registrar_.Add(
          prefs::kClearTabsButton,
          base::BindRepeating(&ClearTabsLink::Update, base::Unretained(this)));
    }
    if (views::View* const row = tab_strip_->new_tab_row()) {
      view_watcher_.Add(row);
    }
    view_watcher_.Add(tab_strip_.get());
    browser_->GetTabStripModel()->AddObserver(this);
  }

  ClearTabsLink(const ClearTabsLink&) = delete;
  ClearTabsLink& operator=(const ClearTabsLink&) = delete;

  ~ClearTabsLink() override {
    event_monitor_.reset();
    if (browser_) {
      browser_->GetTabStripModel()->RemoveObserver(this);
    }
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(label_->GetPreferredSize().width() + 2 * kLinkPadding,
                     kLinkHeight);
  }

  void Layout(PassKey) override { label_->SetBoundsRect(GetLocalBounds()); }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    UpdateColors();
  }

  void AddedToWidget() override {
    widget_observation_.Observe(GetWidget());
    event_monitor_ = views::EventMonitor::CreateWindowMonitor(
        this, GetWidget()->GetNativeWindow(),
        {ui::EventType::kMouseMoved, ui::EventType::kMouseEntered,
         ui::EventType::kMouseExited, ui::EventType::kMouseDragged});
    Update();
  }

  void RemovedFromWidget() override {
    event_monitor_.reset();
    widget_observation_.Reset();
    SetSidebarHovered(false);
  }

  // views::Button:
  void StateChanged(ButtonState old_state) override {
    views::Button::StateChanged(old_state);
    UpdateColors();
  }

  // ui::EventObserver:
  void OnEvent(const ui::Event& event) override {
    if (!event_monitor_ || !sidebar_) {
      return;
    }
    if (event.type() == ui::EventType::kMouseExited &&
        !GetWidget()->GetWindowBoundsInScreen().Contains(
            event_monitor_->GetLastMouseLocation())) {
      SetSidebarHovered(false);
      return;
    }
    SetSidebarHovered(sidebar_->GetVisible() &&
                      sidebar_->GetBoundsInScreen().Contains(
                          event_monitor_->GetLastMouseLocation()));
  }

  // views::WidgetObserver:
  void OnWidgetDestroying(views::Widget* widget) override {
    event_monitor_.reset();
    widget_observation_.Reset();
  }

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override {
    Update();
  }

  void OnTabPinnedStateChanged(tabs::TabInterface* tab, int index) override {
    Update();
  }

  void TabGroupedStateChanged(TabStripModel* tab_strip_model,
                              std::optional<tab_groups::TabGroupId> old_group,
                              std::optional<tab_groups::TabGroupId> new_group,
                              tabs::TabInterface* tab,
                              int index) override {
    Update();
  }

  void OnTabStripModelDestroyed(TabStripModel* tab_strip_model) override {
    tab_strip_model->RemoveObserver(this);
    browser_ = nullptr;
    Update();
  }

 private:
  void UpdateColors() {
    const ui::ColorProvider* const provider = GetColorProvider();
    if (!provider) {
      return;
    }
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    label_->SetEnabledColor(GetFrameTabTitleColor(*provider, /*active=*/false,
                                                  /*hovered=*/hovered));
  }

  void SetSidebarHovered(bool hovered) {
    if (sidebar_hovered_ == hovered) {
      return;
    }
    sidebar_hovered_ = hovered;
    Update();
  }

  void Update() {
    views::View* const row = tab_strip_->new_tab_row();
    Profile* const profile = browser_ ? browser_->GetProfile() : nullptr;
    const bool shown =
        sidebar_hovered_ && profile &&
        profile->GetPrefs()->GetBoolean(prefs::kClearTabsButton) && row &&
        row->GetVisible() && row->width() >= kMinRowWidth &&
        CountClearableTabs(*browser_->GetTabStripModel()) > 0;
    if (row) {
      const gfx::Size size = GetPreferredSize();
      const gfx::Rect row_bounds = row->bounds();
      SetBoundsRect(gfx::Rect(
          row_bounds.right() - kTrailingInset + kLinkPadding - size.width(),
          row_bounds.y() + (row_bounds.height() - size.height()) / 2,
          size.width(), size.height()));
    }
    SetShown(shown);
  }

  void SetShown(bool shown) {
    if (shown_ == shown) {
      return;
    }
    shown_ = shown;
    hide_timer_.Stop();
    SetCanProcessEventsWithinSubtree(shown);
    if (shown) {
      SetVisible(true);
    }
    const bool animates = gfx::Animation::ShouldRenderRichAnimation();
    {
      ui::ScopedLayerAnimationSettings settings(layer()->GetAnimator());
      settings.SetTransitionDuration(animates ? kFadeDuration
                                              : base::TimeDelta());
      settings.SetTweenType(gfx::Tween::EASE_OUT);
      layer()->SetOpacity(shown ? 1.0f : 0.0f);
    }
    if (!shown) {
      hide_timer_.Start(FROM_HERE,
                        animates ? kFadeDuration : base::TimeDelta(),
                        base::BindOnce(
                            [](ClearTabsLink* link) {
                              if (!link->shown_) {
                                link->SetVisible(false);
                              }
                            },
                            base::Unretained(this)));
    }
  }

  void OnPressed() {
    if (browser_) {
      ClearUnpinnedTabs(browser_);
    }
  }

  const raw_ptr<TabStripView> tab_strip_;
  raw_ptr<BrowserWindowInterface> browser_;
  const raw_ptr<views::View> sidebar_;
  raw_ptr<views::Label> label_ = nullptr;

  bool sidebar_hovered_ = false;
  bool shown_ = false;

  std::unique_ptr<views::EventMonitor> event_monitor_;
  base::OneShotTimer hide_timer_;
  PrefChangeRegistrar pref_change_registrar_;
  ViewWatcher view_watcher_{
      base::BindRepeating(&ClearTabsLink::Update, base::Unretained(this)),
      base::DoNothing()};
  base::ScopedObservation<views::Widget, views::WidgetObserver>
      widget_observation_{this};
};

BEGIN_METADATA(ClearTabsLink)
END_METADATA

std::vector<views::View*> GetTidyViews(TabStripView* tab_strip) {
  std::vector<views::View*> views;
  for (views::View* child : tab_strip->children()) {
    if (child->GetProperty(kRimeSidebarTidyViewKey)) {
      views.push_back(child);
    }
  }
  return views;
}

}  // namespace

void AttachSidebarTidy(TabStripView* tab_strip,
                       BrowserWindowInterface* browser,
                       views::View* sidebar) {
  if (!tab_strip || !browser || !GetTidyViews(tab_strip).empty()) {
    return;
  }
  // Added last, so they draw over the tab list and get events first.
  views::View* const pill = tab_strip->AddChildView(
      CreateOffscreenTabsPill(tab_strip, browser));
  pill->SetProperty(kRimeSidebarTidyViewKey, true);
  if (tab_strip->new_tab_row()) {
    views::View* const link = tab_strip->AddChildView(
        std::make_unique<ClearTabsLink>(tab_strip, browser, sidebar));
    link->SetProperty(kRimeSidebarTidyViewKey, true);
  }
}

void DetachSidebarTidy(TabStripView* tab_strip) {
  if (!tab_strip) {
    return;
  }
  for (views::View* view : GetTidyViews(tab_strip)) {
    tab_strip->RemoveChildViewT(view);
  }
}

}  // namespace rime
