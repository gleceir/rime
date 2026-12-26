// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_VIEWS_RIME_FLOATING_URL_BAR_CONTROLLER_H_
#define CHROME_BROWSER_UI_VIEWS_RIME_FLOATING_URL_BAR_CONTROLLER_H_

#include <cstddef>
#include <optional>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/rect.h"
#include "chrome/browser/ui/rime/floating_url_bar.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "content/public/browser/web_contents_observer.h"
#include "ui/views/focus/focus_manager.h"
#include "ui/views/view_observer.h"
#include "ui/views/widget/widget_observer.h"
#include "url/gurl.h"

class BrowserView;
class LocationBar;
class LocationBarView;

namespace views {
class View;
}

namespace rime {

class FloatingUrlBarHost;
class FloatingUrlBarShortcuts;

// Whether `location_bar` is floating over the page.
bool IsFloatingLocationBar(const LocationBar* location_bar);

// Whether a location bar floats in any window. While one does, the omnibox
// suggestions take the new tab page's search box style (app.css in
// new-tab-page.patch and new-tab-page-suggestions.patch).
bool IsAnyLocationBarFloating();

// Tells the floating bar how tall the suggestions panel that opened under
// `location_bar` is, counting the bar itself, or 0 when it closed. The box
// grows to fill it, so the whole panel is one piece of the box's acrylic.
void SetFloatingPanelHeight(const LocationBar* location_bar, int height);

// The new tab page's search box, for the floating bar and its suggestions:
// rows 44 DIP tall, inset 8 DIP from the box's sides with 8 DIP corners, and
// 8 DIP below the last one; icons centered 26 DIP and text starting 50 DIP
// from the box's edge; text 2 px larger than the omnibox's (16 px).
inline constexpr int kFloatingRowHeight = 44;
inline constexpr int kFloatingRowInset = 8;
inline constexpr int kFloatingRowRadius = 8;
inline constexpr int kFloatingBottomPadding = 8;
inline constexpr int kFloatingIconCenterX = 26;
inline constexpr int kFloatingTextX = 50;
inline constexpr int kFloatingFontSizeDelta = 2;

// The search box's row tints, over its fill, and its addresses in Rime's teal.
SkColor GetFloatingRowColor(bool dark, bool selected);
SkColor GetFloatingUrlColor(bool dark);

// Floats the location bar over the page, like Zen's URL bar. It moves the
// toolbar's LocationBarView into a box above the contents, the new tab page's
// search box, and back again, so the omnibox and everything in it keep
// working as they are; a placeholder keeps the toolbar's layout still while
// the bar is away.
//
// It also hides the location bar in the toolbar over the new tab page, where
// the page's own search box is the place to type, unless it has focus.
class FloatingUrlBarController : public FloatingUrlBar,
                                 public TabStripModelObserver,
                                 public content::WebContentsObserver,
                                 public views::FocusChangeListener,
                                 public views::ViewObserver,
                                 public views::WidgetObserver {
 public:
  explicit FloatingUrlBarController(BrowserView* browser_view);
  FloatingUrlBarController(const FloatingUrlBarController&) = delete;
  FloatingUrlBarController& operator=(const FloatingUrlBarController&) = delete;
  ~FloatingUrlBarController() override;

  bool is_floating() const { return placeholder_ != nullptr; }

  // Puts the location bar back in the toolbar. With `focus_page`, also moves
  // focus to the page.
  void Close(bool focus_page);

  // Places the floating card over the page.
  void UpdateBounds();

  // See SetFloatingPanelHeight().
  void SetPanelHeight(int height);

  // FloatingUrlBar:
  bool ShowForNewTab() override;
  bool ShowForFocus() override;
  bool IsOpeningNewTab() const override;

  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;

  // content::WebContentsObserver:
  void DidStartNavigation(
      content::NavigationHandle* navigation_handle) override;
  void DidFinishNavigation(
      content::NavigationHandle* navigation_handle) override;

  // views::FocusChangeListener:
  void OnWillChangeFocus(views::View* focused_before,
                         views::View* focused_now) override {}
  void OnDidChangeFocus(views::View* focused_before,
                        views::View* focused_now) override;

  // views::ViewObserver:
  void OnViewBoundsChanged(views::View* observed_view) override;

  // views::WidgetObserver:
  void OnWidgetDestroying(views::Widget* widget) override;

 private:
  enum class Reason {
    kNewTab,
    kFocus,
  };

  UrlBarFloatMode GetMode() const;
  bool CanFloat() const;
  LocationBarView* GetLocationBar() const;

  // Moves the location bar into the floating card.
  void Float(Reason reason);
  void FloatFocusedLocationBar();
  void CloseIfFocusLeft();

  // Whether the row of shortcuts shows under the text: in a bar for a new
  // tab, while no suggestions are open.
  bool ShouldShowShortcuts() const;
  // Opens a shortcut's site in a new tab, as the bar would.
  void OpenShortcut(const GURL& url, int event_flags);

  // Samples the page under the box, so its tint keeps the text and icons
  // readable over it.
  void SampleUnderBox();
  void OnSampledUnderBox(float darkest, float brightest);

  bool ShouldHideToolbarLocationBar() const;
  // Hides or shows the location bar in the toolbar for the new tab page.
  void UpdateToolbarLocationBar();

  const raw_ptr<BrowserView> browser_view_;
  raw_ptr<FloatingUrlBarHost> host_ = nullptr;
  raw_ptr<FloatingUrlBarShortcuts> shortcuts_ = nullptr;
  // Holds the location bar's place in the toolbar while it floats.
  raw_ptr<views::View> placeholder_ = nullptr;
  Reason reason_ = Reason::kFocus;
  // What was typed in a bar for a new tab that was closed without going
  // anywhere, as Zen keeps it.
  std::u16string new_tab_draft_;
  // The omnibox's font in the toolbar, put back when the bar lands.
  std::optional<gfx::FontList> docked_font_;
  // The part of the page last sampled under the box, cleared when the page
  // changes.
  gfx::Rect sampled_box_;
  // The suggestions panel's height, from SetFloatingPanelHeight().
  int panel_height_ = 0;
  // Set while the location bar is moving, when focus changes are our own.
  bool moving_ = false;
  // Set once the window is going away, when nothing else needs to hear that
  // the bar closed.
  bool destroying_ = false;
  bool toolbar_location_bar_hidden_ = false;
  raw_ptr<views::FocusManager> focus_manager_ = nullptr;

  base::ScopedObservation<views::View, views::ViewObserver>
      contents_observation_{this};
  base::ScopedObservation<views::Widget, views::WidgetObserver>
      widget_observation_{this};
  base::WeakPtrFactory<FloatingUrlBarController> weak_factory_{this};
};

}  // namespace rime

#endif  // CHROME_BROWSER_UI_VIEWS_RIME_FLOATING_URL_BAR_CONTROLLER_H_
