// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_PANE_DRAG_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_PANE_DRAG_H_

#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/events/event_handler.h"
#include "ui/gfx/animation/animation_delegate.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/views/view_observer.h"
#include "ui/views/view_tracker.h"
#include "ui/views/widget/widget_observer.h"

class TabStripModel;

namespace content {
class WebContents;
}

namespace gfx {
class Canvas;
}

namespace ui {
class ColorProvider;
}

namespace views {
class View;
class ViewTargeterDelegate;
class Widget;
}  // namespace views

namespace rime {

class SplitTrayView;

// Where the split's pages are, as the view that holds them lays them out.
struct SplitPanes {
  SplitPanes();
  SplitPanes(const SplitPanes&);
  SplitPanes& operator=(const SplitPanes&);
  ~SplitPanes();

  // Each page's card, its header row included, in the holding view.
  std::array<gfx::Rect, 2> cards;
  std::array<raw_ptr<content::WebContents>, 2> contents = {nullptr, nullptr};
  // What draws each page's card, hidden while it is lifted: the page, and
  // its header row or the toolbar that heads it.
  std::array<raw_ptr<views::View>, 2> page_views = {nullptr, nullptr};
  std::array<raw_ptr<views::View>, 2> header_views = {nullptr, nullptr};
  // What paints the cards' shadows.
  raw_ptr<SplitTrayView> tray = nullptr;
  // The window's caption buttons, in the holding view, which the drag keeps
  // clear of; empty when no card is under them.
  gfx::Rect caption_buttons;
  int active_index = 0;
  int header_height = 0;
  bool stacked = false;
};

// Drags a split page by its grip, as in Dia. The page's card lifts and
// follows the pointer. Dropped on the other page, the two swap sides; dropped
// on the tab list, or well outside the pages, the split comes apart and the
// other page shows alone. Anywhere else, or on Esc, nothing changes.
//
// The drag is drawn in a window of its own over the browser's, from
// snapshots of the pages, each part on a layer of its own: following the
// pointer moves a layer, and the lift, the zones and the drop animate on the
// compositor, so nothing is laid out or painted again while the pointer moves.
class SplitPaneDrag : public views::ViewObserver,
                      public views::WidgetObserver,
                      public ui::EventHandler,
                      public gfx::AnimationDelegate {
 public:
  SplitPaneDrag(views::View* host, TabStripModel* tab_strip_model);
  SplitPaneDrag(const SplitPaneDrag&) = delete;
  SplitPaneDrag& operator=(const SplitPaneDrag&) = delete;
  ~SplitPaneDrag() override;

  // The drag for the split in `view`'s window, if there is one.
  static SplitPaneDrag* ForView(const views::View* view);

  // The grip at the start of the toolbar, which shows while the toolbar heads
  // a split page's card.
  static void SetToolbarGrip(views::Widget* widget, views::View* grip);

  // The pages, while they have header rows; nothing otherwise.
  void SetPanes(std::optional<SplitPanes> panes);
  bool HasPanes() const { return panes_.has_value(); }
  content::WebContents* GetActiveContents() const;
  TabStripModel* tab_strip_model() const { return tab_strip_model_; }

  // For the view that holds the pages. The toolbar heads the active page's
  // card and lies over that view there, so the row belongs to the toolbar.
  std::unique_ptr<views::ViewTargeterDelegate> CreateHostTargeterDelegate();
  std::optional<gfx::Rect> GetToolbarRow() const;

  // From a grip. A press with no drag returns false from Release(), and the
  // grip treats it as a click.
  void Press(content::WebContents* contents, const gfx::Point& screen_point);
  void Drag(const gfx::Point& screen_point);
  bool Release(const gfx::Point& screen_point);
  // Calls the drag off: the card glides back to its place.
  void Cancel();
  bool IsDragging() const { return dragging_; }

  // views::ViewObserver:
  void OnViewAddedToWidget(views::View* observed_view) override;
  void OnViewRemovedFromWidget(views::View* observed_view) override;

  // views::WidgetObserver:
  void OnWidgetActivationChanged(views::Widget* widget, bool active) override;
  void OnWidgetDestroying(views::Widget* widget) override;

  // ui::EventHandler:
  void OnKeyEvent(ui::KeyEvent* event) override;

  // gfx::AnimationDelegate:
  void AnimationProgressed(const gfx::Animation* animation) override;

 private:
  enum class Zone { kNone, kSwap, kSeparate };
  struct HiddenView;
  struct HiddenPage;

  void Register(views::Widget* widget);
  void Unregister(views::Widget* widget);
  void UpdateToolbarGrip();

  void StartDrag();
  void BuildOverlay();
  void OnSnapshot(int index, gfx::ImageSkia image);
  // Hides the real card, shows the lifted one and starts the lift.
  void Lift();
  void Update(const gfx::Point& screen_point);
  void ApplyFollow();
  void ApplyLiftState(base::TimeDelta duration, gfx::Tween::Type tween);
  void UpdateChip();
  // Stops following the pointer, keeping what is on screen.
  void StopTracking();
  // Makes the drop in `zone`, or none, and animates the drag to its end.
  void Settle(Zone zone);
  void CommitSwap();
  // Takes the drag off the screen and shows the real cards.
  void Finish();

  // Hides card `index` where it is, so the window shows through its place.
  void HideCard(int index);
  void ShowCards();
  void Swap();
  void Separate();

  gfx::Rect GetCardInRoot(int index) const;

  const raw_ptr<views::View> host_;
  const raw_ptr<TabStripModel> tab_strip_model_;
  std::optional<SplitPanes> panes_;

  // The press, and the drag it turns into.
  bool pressed_ = false;
  bool dragging_ = false;
  // Whether the last press became a drag, even one called off since.
  bool moved_ = false;
  // Whether the lifted card is on screen, in place of the real one.
  bool lifted_ = false;
  int dragged_index_ = 0;
  base::WeakPtr<content::WebContents> dragged_;
  base::WeakPtr<content::WebContents> other_;
  // In the browser's root view.
  gfx::Point press_point_;
  gfx::Point pointer_;
  std::array<gfx::Rect, 2> cards_;
  Zone zone_ = Zone::kNone;
  std::array<gfx::ImageSkia, 2> snapshots_;
  std::array<bool, 2> snapshot_pending_ = {false, false};

  // How far the card has caught up with the pointer since it lifted, and how
  // far it follows the pointer across the split, which it does only while it
  // would come out of it.
  gfx::SlideAnimation catch_up_{this};
  gfx::SlideAnimation free_follow_{this};
  gfx::Vector2dF shown_offset_;
  // How far the pointer had moved when the card lifted.
  gfx::Vector2dF lift_offset_;

  // The end of a drop's animation.
  base::OneShotTimer finish_timer_;
  base::OneShotTimer lift_timer_;

  // The views hidden while their cards are lifted, and whether the drag gave
  // them their layer.
  std::vector<std::unique_ptr<HiddenView>> hidden_views_;
  std::vector<std::unique_ptr<HiddenPage>> hidden_pages_;
  std::array<bool, 2> lifted_panes_ = {false, false};
  views::ViewTracker lifted_tray_;

  // The window the drag is drawn in, and its parts.
  std::unique_ptr<views::Widget> overlay_;
  raw_ptr<views::View> slot_view_ = nullptr;
  raw_ptr<views::View> veil_view_ = nullptr;
  raw_ptr<views::View> other_card_view_ = nullptr;
  raw_ptr<views::View> follow_view_ = nullptr;
  raw_ptr<views::View> lift_view_ = nullptr;
  raw_ptr<views::View> shadow_view_ = nullptr;
  raw_ptr<views::View> card_view_ = nullptr;
  raw_ptr<views::View> chip_view_ = nullptr;
  raw_ptr<views::Widget> event_widget_ = nullptr;

  base::ScopedObservation<views::View, views::ViewObserver> host_observation_{
      this};
  base::ScopedObservation<views::Widget, views::WidgetObserver>
      widget_observation_{this};
  base::WeakPtrFactory<SplitPaneDrag> weak_factory_{this};
};

// The grip's two columns of three dots, centered on `center`, and the faint
// rounded chip behind them on hover.
void PaintSplitGrip(gfx::Canvas* canvas,
                    const gfx::PointF& center,
                    SkColor foreground,
                    bool hovered);

// The grip's hover chip, centered as the dots are.
gfx::RectF GetSplitGripChipBounds(const gfx::PointF& center);

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_SPLIT_PANE_DRAG_H_
