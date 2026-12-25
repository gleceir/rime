// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/views/rime/offscreen_tabs_pill.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_multi_source_observation.h"
#include "base/scoped_observation.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "cc/paint/paint_flags.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/rime/rime_prefs.h"
#include "chrome/browser/ui/tab_ui_helper.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "chrome/browser/ui/views/tabs/common/tab_strip_view.h"
#include "chrome/browser/ui/views/tabs/common/tab_view.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/scoped_layer_animation_settings.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/linear_animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/font.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_observer.h"
#include "ui/views/view_utils.h"

namespace rime {
namespace {

// Dia's TabOverflowIndicatorView: 28 tall and fully rounded.
constexpr int kPillHeight = 28;
constexpr float kPillRadius = kPillHeight / 2.0f;
constexpr int kHorizontalPadding = 9;
constexpr int kChildSpacing = 6;
constexpr int kFaviconSize = 16;
constexpr int kArrowSize = 14;
constexpr int kFontSize = 12;
// Space between the pill and the edge of the list.
constexpr int kEdgeInset = 6;
// Narrower than this, the sidebar is collapsed to icons.
constexpr int kMinListWidth = 120;
// The material: the toast's acrylic, over the blurred tabs.
constexpr float kBlurSigma = 16.0f;

constexpr base::TimeDelta kFadeDuration = base::Milliseconds(150);
constexpr base::TimeDelta kScrollDuration = base::Milliseconds(220);
// Tab layout animates; look again once it has settled.
constexpr base::TimeDelta kSettleDelay = base::Milliseconds(300);

bool Animates() {
  return gfx::Animation::ShouldRenderRichAnimation();
}

void CollectTabViews(views::View* view, std::vector<TabView*>& out) {
  if (!view->GetVisible()) {
    return;
  }
  if (auto* const tab = views::AsViewClass<TabView>(view)) {
    if (tab->height() > 0) {
      out.push_back(tab);
    }
    return;
  }
  for (views::View* child : view->children()) {
    CollectTabViews(child, out);
  }
}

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

class OffscreenTabsPill : public views::Button,
                          public TabStripModelObserver {
  METADATA_HEADER(OffscreenTabsPill, views::Button)

 public:
  OffscreenTabsPill(TabStripView* tab_strip, BrowserWindowInterface* browser)
      : views::Button(base::BindRepeating(&OffscreenTabsPill::OnPressed,
                                          base::Unretained(this))),
        browser_(browser),
        scroll_view_(tab_strip->unpinned_tabs_scroll_view()) {
    SetProperty(views::kViewIgnoredByLayoutKey, true);
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    layer()->SetBackgroundBlur(kBlurSigma);
    layer()->SetRoundedCornerRadius(gfx::RoundedCornersF(kPillRadius));
    layer()->SetIsFastRoundedCorner(true);
    layer()->SetOpacity(0.0f);
    SetVisible(false);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  kPillRadius);

    auto* const layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::VH(0, kHorizontalPadding), kChildSpacing));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    favicon_ = AddChildView(std::make_unique<views::ImageView>());
    favicon_->SetImageSize(gfx::Size(kFaviconSize, kFaviconSize));
    favicon_->SetCanProcessEventsWithinSubtree(false);

    count_ = AddChildView(std::make_unique<views::Label>());
    count_->SetAutoColorReadabilityEnabled(false);
    // The pill's layer isn't opaque.
    count_->SetSubpixelRenderingEnabled(false);
    count_->SetBackgroundColor(SK_ColorTRANSPARENT);
    count_->SetCanProcessEventsWithinSubtree(false);
    const gfx::FontList& font = count_->font_list();
    count_->SetFontList(
        font.DeriveWithSizeDelta(kFontSize - font.GetFontSize())
            .DeriveWithWeight(gfx::Font::Weight::MEDIUM));

    arrow_ = AddChildView(std::make_unique<views::ImageView>());
    arrow_->SetImageSize(gfx::Size(kArrowSize, kArrowSize));
    arrow_->SetCanProcessEventsWithinSubtree(false);

    scroll_animation_.SetDuration(kScrollDuration);

    if (Profile* const profile = browser_->GetProfile()) {
      pref_change_registrar_.Init(profile->GetPrefs());
      pref_change_registrar_.Add(
          prefs::kOffscreenTabsPill,
          base::BindRepeating(&OffscreenTabsPill::Update,
                              base::Unretained(this)));
    }
    if (scroll_view_) {
      view_watcher_.Add(scroll_view_.get());
      scroll_subscription_ = scroll_view_->AddContentsScrolledCallback(
          base::BindRepeating(&OffscreenTabsPill::Update,
                              base::Unretained(this)));
    }
    browser_->GetTabStripModel()->AddObserver(this);
  }

  OffscreenTabsPill(const OffscreenTabsPill&) = delete;
  OffscreenTabsPill& operator=(const OffscreenTabsPill&) = delete;

  ~OffscreenTabsPill() override {
    if (browser_) {
      browser_->GetTabStripModel()->RemoveObserver(this);
    }
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(
        GetLayoutManager()->GetPreferredSize(this, available_size).width(),
        kPillHeight);
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    UpdateColors();
  }

  void AddedToWidget() override { ScheduleUpdate(); }

  void OnPaintBackground(gfx::Canvas* canvas) override {
    const bool dark = IsDark();
    const bool hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    const gfx::RectF bounds(GetLocalBounds());
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    // The toast's acrylic tint, a step brighter under the pointer.
    SkColor fill = dark ? SkColorSetARGB(0xCC, 0x17, 0x17, 0x17)
                        : SkColorSetARGB(0xCC, 0xF3, 0xF3, 0xF3);
    if (hovered) {
      fill = color_utils::AlphaBlend(dark ? SK_ColorWHITE : SK_ColorBLACK,
                                     fill, 0.06f);
    }
    flags.setColor(fill);
    canvas->DrawRoundRect(bounds, kPillRadius, flags);

    // A 1px flyout stroke.
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1.0f);
    flags.setColor(dark ? SkColorSetA(SK_ColorWHITE, 0x17)
                        : SkColorSetA(SK_ColorBLACK, 0x14));
    gfx::RectF stroke = bounds;
    stroke.Inset(0.5f);
    canvas->DrawRoundRect(stroke, kPillRadius - 0.5f, flags);
  }

  // views::Button:
  void StateChanged(ButtonState old_state) override {
    views::Button::StateChanged(old_state);
    UpdateColors();
    SchedulePaint();
  }

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override {
    ScheduleUpdate();
  }

  void OnTabChangedAt(tabs::TabInterface* tab,
                      TabChangeType change_type) override {
    // The selected tab's favicon may have changed.
    if (shown_ && tab == browser_->GetTabStripModel()->GetActiveTab()) {
      ScheduleUpdate();
    }
  }

  void OnTabStripModelDestroyed(TabStripModel* tab_strip_model) override {
    tab_strip_model->RemoveObserver(this);
    browser_ = nullptr;
  }

  // From view_watcher_:
  void OnWatchedViewDeleting(views::View* observed_view) {
    if (observed_view == scroll_view_) {
      scroll_subscription_ = {};
      scroll_view_ = nullptr;
    }
    if (observed_view == observed_contents_) {
      observed_contents_ = nullptr;
    }
  }

  // views::AnimationDelegateViews, which views::Button already is:
  void AnimationProgressed(const gfx::Animation* animation) override {
    if (animation != &scroll_animation_) {
      views::Button::AnimationProgressed(animation);
      return;
    }
    if (!scroll_view_) {
      return;
    }
    const double t = gfx::Tween::CalculateValue(
        gfx::Tween::EASE_OUT, animation->GetCurrentValue());
    scroll_view_->ScrollToOffset(gfx::PointF(
        scroll_start_.x(),
        gfx::Tween::FloatValueBetween(t, scroll_start_.y(), scroll_target_)));
  }

 private:
  bool IsDark() const {
    const ui::ColorProvider* const provider = GetColorProvider();
    return provider &&
           color_utils::IsDark(provider->GetColor(ui::kColorPrimaryBackground));
  }

  void UpdateColors() {
    const ui::ColorProvider* const provider = GetColorProvider();
    if (!provider) {
      return;
    }
    const SkColor color = provider->GetColor(ui::kColorPrimaryForeground);
    count_->SetEnabledColor(color);
    arrow_->SetImage(ui::ImageModel::FromVectorIcon(
        above_ ? kArrowUpwardIcon : kArrowDownwardAltIcon, color, kArrowSize));
  }

  void ScheduleUpdate() {
    settle_timer_.Start(FROM_HERE, kSettleDelay,
                        base::BindOnce(&OffscreenTabsPill::Update,
                                       base::Unretained(this)));
    if (update_pending_) {
      return;
    }
    update_pending_ = true;
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&OffscreenTabsPill::Update,
                                  weak_ptr_factory_.GetWeakPtr()));
  }

  bool IsEnabled() const {
    Profile* const profile = browser_ ? browser_->GetProfile() : nullptr;
    return profile &&
           profile->GetPrefs()->GetBoolean(prefs::kOffscreenTabsPill);
  }

  // Finds the selected tab's view in the unpinned list, or null.
  TabView* FindActiveTabView(const std::vector<TabView*>& tab_views) const {
    const tabs::TabInterface* const active =
        browser_->GetTabStripModel()->GetActiveTab();
    if (!active) {
      return nullptr;
    }
    for (TabView* tab_view : tab_views) {
      if (tab_view->GetTabInterface() == active) {
        return tab_view;
      }
    }
    return nullptr;
  }

  void Update() {
    update_pending_ = false;
    views::View* const contents = scroll_view_ ? scroll_view_->contents()
                                               : nullptr;
    // The contents are set after the pill is made, and may be replaced.
    if (contents != observed_contents_) {
      if (observed_contents_) {
        view_watcher_.Remove(observed_contents_.get());
      }
      observed_contents_ = contents;
      if (observed_contents_) {
        view_watcher_.Add(observed_contents_.get());
      }
    }
    if (!browser_ || !contents || !IsEnabled() || !scroll_view_->GetVisible() ||
        scroll_view_->width() < kMinListWidth ||
        scroll_animation_.is_animating()) {
      SetShown(false);
      return;
    }
    const gfx::Rect visible = scroll_view_->GetVisibleRect();
    if (visible.height() <= 0) {
      SetShown(false);
      return;
    }

    std::vector<TabView*> tab_views;
    CollectTabViews(contents, tab_views);
    TabView* const active_view = FindActiveTabView(tab_views);
    if (!active_view) {
      SetShown(false);
      return;
    }
    const gfx::Rect active_bounds = views::View::ConvertRectToTarget(
        active_view, contents, active_view->GetLocalBounds());
    gfx::Rect shown_part = active_bounds;
    shown_part.Intersect(visible);
    // Shown while less than half of the selected tab is in view.
    if (shown_part.height() * 2 >= active_bounds.height()) {
      SetShown(false);
      return;
    }
    above_ = active_bounds.CenterPoint().y() < visible.CenterPoint().y();

    // The other tabs scrolled out on that side.
    int hidden = 0;
    for (TabView* tab_view : tab_views) {
      if (tab_view == active_view) {
        continue;
      }
      const gfx::Rect bounds = views::View::ConvertRectToTarget(
          tab_view, contents, tab_view->GetLocalBounds());
      if (above_ ? bounds.bottom() <= visible.y()
                 : bounds.y() >= visible.bottom()) {
        ++hidden;
      }
    }

    tabs::TabInterface* const active =
        browser_->GetTabStripModel()->GetActiveTab();
    if (TabUIHelper* const helper = TabUIHelper::From(active)) {
      favicon_->SetImage(helper->GetFavicon());
      GetViewAccessibility().SetName(
          u"Scroll to the current tab, " + helper->GetTitle());
    }
    count_->SetText(u"+" + base::NumberToString16(hidden));
    count_->SetVisible(hidden > 0);
    UpdateColors();
    SetTooltipText(above_ ? u"The current tab is above"
                          : u"The current tab is below");

    // Centered over the list, at the edge the tab went past.
    const gfx::Size size = GetPreferredSize();
    const gfx::Rect list = scroll_view_->bounds();
    const int width = std::min(size.width(), list.width() - 2 * kEdgeInset);
    const int x = list.x() + (list.width() - width) / 2;
    const int y = above_ ? list.y() + kEdgeInset
                         : list.bottom() - kEdgeInset - kPillHeight;
    SetBoundsRect(gfx::Rect(x, y, width, kPillHeight));
    SetShown(true);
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
    {
      ui::ScopedLayerAnimationSettings settings(layer()->GetAnimator());
      settings.SetTransitionDuration(Animates() ? kFadeDuration
                                                : base::TimeDelta());
      settings.SetTweenType(gfx::Tween::EASE_OUT);
      layer()->SetOpacity(shown ? 1.0f : 0.0f);
    }
    if (!shown) {
      // Out of the focus order and the accessibility tree once faded.
      hide_timer_.Start(FROM_HERE,
                        Animates() ? kFadeDuration : base::TimeDelta(),
                        base::BindOnce(
                            [](OffscreenTabsPill* pill) {
                              if (!pill->shown_) {
                                pill->SetVisible(false);
                              }
                            },
                            base::Unretained(this)));
    }
  }

  void OnPressed() {
    if (!scroll_view_ || !browser_) {
      return;
    }
    views::View* const contents = scroll_view_->contents();
    if (!contents) {
      return;
    }
    std::vector<TabView*> tab_views;
    CollectTabViews(contents, tab_views);
    TabView* const active_view = FindActiveTabView(tab_views);
    if (!active_view) {
      return;
    }
    const gfx::Rect active_bounds = views::View::ConvertRectToTarget(
        active_view, contents, active_view->GetLocalBounds());
    const gfx::Rect visible = scroll_view_->GetVisibleRect();
    // Bring the tab to the middle of the list.
    const int max_offset = std::max(0, contents->height() - visible.height());
    const int target = std::clamp(
        active_bounds.y() - (visible.height() - active_bounds.height()) / 2, 0,
        max_offset);

    SetShown(false);
    scroll_start_ = scroll_view_->CurrentOffset();
    scroll_target_ = target;
    if (Animates()) {
      scroll_animation_.Start();
    } else {
      scroll_view_->ScrollToOffset(gfx::PointF(scroll_start_.x(), target));
    }
  }

  void AnimationEnded(const gfx::Animation* animation) override {
    if (animation != &scroll_animation_) {
      views::Button::AnimationEnded(animation);
      return;
    }
    AnimationProgressed(animation);
    ScheduleUpdate();
  }

  raw_ptr<BrowserWindowInterface> browser_;
  raw_ptr<views::ScrollView> scroll_view_;
  raw_ptr<views::View> observed_contents_ = nullptr;

  raw_ptr<views::ImageView> favicon_ = nullptr;
  raw_ptr<views::Label> count_ = nullptr;
  raw_ptr<views::ImageView> arrow_ = nullptr;

  bool shown_ = false;
  bool above_ = false;
  bool update_pending_ = false;

  gfx::LinearAnimation scroll_animation_{this};
  gfx::PointF scroll_start_;
  float scroll_target_ = 0;

  base::OneShotTimer settle_timer_;
  base::OneShotTimer hide_timer_;
  PrefChangeRegistrar pref_change_registrar_;
  base::CallbackListSubscription scroll_subscription_;
  ViewWatcher view_watcher_{
      base::BindRepeating(&OffscreenTabsPill::ScheduleUpdate,
                          base::Unretained(this)),
      base::BindRepeating(&OffscreenTabsPill::OnWatchedViewDeleting,
                          base::Unretained(this))};
  base::WeakPtrFactory<OffscreenTabsPill> weak_ptr_factory_{this};
};

BEGIN_METADATA(OffscreenTabsPill)
END_METADATA

}  // namespace

std::unique_ptr<views::View> CreateOffscreenTabsPill(
    TabStripView* tab_strip,
    BrowserWindowInterface* browser) {
  return std::make_unique<OffscreenTabsPill>(tab_strip, browser);
}

}  // namespace rime
